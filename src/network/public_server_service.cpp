#include "public_server_service.hpp"

#include "interface_addresses.hpp"

#include <asio/connect.hpp>
#include <asio/post.hpp>
#include <asio/streambuf.hpp>
#include <asio/ip/tcp.hpp>
#include <asio/read.hpp>
#include <asio/read_until.hpp>
#include <asio/ssl/host_name_verification.hpp>
#include <asio/ssl/stream.hpp>
#include <asio/write.hpp>

#include <openssl/evp.h>
#include <openssl/pem.h>
#include <openssl/rsa.h>
#include <openssl/ssl.h>
#include <openssl/x509.h>

#include <QByteArray>
#include <QJsonArray>
#include <QJsonDocument>
#include <QDateTime>
#include <QJsonObject>
#include <QUrl>

#include <algorithm>
#include <array>
#include <chrono>
#include <cctype>
#include <memory>
#include <sstream>
#include <string>
#include <unordered_set>
#include <utility>
#include <vector>

#ifdef _WIN32
#include <winsock2.h>
#include <windows.h>
#include <wincrypt.h>
#endif

namespace local_team::network {
namespace {

using KeyPtr = std::unique_ptr<EVP_PKEY, decltype(&EVP_PKEY_free)>;
using BioPtr = std::unique_ptr<BIO, decltype(&BIO_free)>;
using DigestContextPtr = std::unique_ptr<EVP_MD_CTX, decltype(&EVP_MD_CTX_free)>;
using Tcp = asio::ip::tcp;

[[nodiscard]] std::string compact_json(const QJsonValue& value)
{
    QJsonDocument document;
    if (value.isArray()) document = QJsonDocument(value.toArray());
    else document = QJsonDocument(value.toObject());
    const QByteArray bytes = document.toJson(QJsonDocument::Compact);
    return {bytes.constData(), static_cast<std::size_t>(bytes.size())};
}

[[nodiscard]] std::expected<std::string, std::string> sign_payload(
    settings::PreferencesService& preferences, FriendsService& friends, std::string_view payload)
{
    const auto keypair_value = preferences.get("account.keypair");
    if (!keypair_value || !*keypair_value) return std::unexpected("account key unavailable");
    const QByteArray keypair_json((**keypair_value).data(), static_cast<qsizetype>((**keypair_value).size()));
    const auto keypair_document = QJsonDocument::fromJson(keypair_json);
    if (!keypair_document.isObject()) return std::unexpected("account key unavailable");
    const QByteArray private_pem = keypair_document.object().value(QStringLiteral("privateKey")).toString().toUtf8();
    BioPtr bio(BIO_new_mem_buf(private_pem.constData(), private_pem.size()), BIO_free);
    KeyPtr key(bio ? PEM_read_bio_PrivateKey(bio.get(), nullptr, nullptr, nullptr) : nullptr, EVP_PKEY_free);
    if (!key) return std::unexpected("account key unavailable");

    const QByteArray bytes(payload.data(), static_cast<qsizetype>(payload.size()));
    DigestContextPtr context(EVP_MD_CTX_new(), EVP_MD_CTX_free);
    EVP_PKEY_CTX* key_context = nullptr;
    if (!context || EVP_DigestSignInit(context.get(), &key_context, EVP_sha256(), nullptr, key.get()) != 1 ||
        EVP_PKEY_CTX_set_rsa_padding(key_context, RSA_PKCS1_PSS_PADDING) <= 0 ||
        EVP_PKEY_CTX_set_rsa_pss_saltlen(key_context, -1) <= 0 ||
        EVP_DigestSignUpdate(context.get(), bytes.constData(), static_cast<std::size_t>(bytes.size())) != 1) {
        return std::unexpected("payload signing failed");
    }
    std::size_t signature_size = 0;
    if (EVP_DigestSignFinal(context.get(), nullptr, &signature_size) != 1) {
        return std::unexpected("payload signing failed");
    }
    QByteArray signature(static_cast<qsizetype>(signature_size), Qt::Uninitialized);
    if (EVP_DigestSignFinal(context.get(), reinterpret_cast<unsigned char*>(signature.data()), &signature_size) != 1) {
        return std::unexpected("payload signing failed");
    }
    signature.resize(static_cast<qsizetype>(signature_size));

    QJsonObject envelope;
    envelope.insert(QStringLiteral("id"), QString::fromStdString(friends.account_id()));
    envelope.insert(QStringLiteral("publicKey"), QString::fromStdString(friends.public_key_base64()));
    envelope.insert(QStringLiteral("payload"), QString::fromLatin1(bytes.toBase64()));
    envelope.insert(QStringLiteral("signature"), QString::fromLatin1(signature.toBase64()));
    return compact_json(envelope);
}

[[nodiscard]] bool add_windows_roots(asio::ssl::context& context)
{
#ifdef _WIN32
    HCERTSTORE store = CertOpenSystemStoreW(0, L"ROOT");
    if (store == nullptr) return false;
    PCCERT_CONTEXT certificate = nullptr;
    X509_STORE* trusted = SSL_CTX_get_cert_store(context.native_handle());
    while ((certificate = CertEnumCertificatesInStore(store, certificate)) != nullptr) {
        const unsigned char* cursor = certificate->pbCertEncoded;
        X509* raw = d2i_X509(nullptr, &cursor, static_cast<long>(certificate->cbCertEncoded));
        if (raw != nullptr) {
            (void)X509_STORE_add_cert(trusted, raw);
            X509_free(raw);
        }
    }
    CertCloseStore(store, 0);
    return true;
#else
    try {
        context.set_default_verify_paths();
        return true;
    } catch (...) {
        return false;
    }
#endif
}

class HttpsPost final : public std::enable_shared_from_this<HttpsPost> {
public:
    using Completion = std::function<void(bool, std::string)>;

    HttpsPost(asio::io_context& io, asio::ssl::context& tls, QUrl url,
        std::string route, std::string body, Completion completion)
        : resolver_(io), stream_(io, tls), timeout_(io), url_(std::move(url)),
          route_(std::move(route)), body_(std::move(body)), completion_(std::move(completion))
    {
    }

    void start()
    {
        const std::string host = url_.host(QUrl::FullyEncoded).toStdString();
        const std::string port = std::to_string(url_.port(443));
        if (SSL_set_tlsext_host_name(stream_.native_handle(), host.c_str()) != 1) {
            finish(false, {});
            return;
        }
        stream_.set_verify_mode(asio::ssl::verify_peer);
        stream_.set_verify_callback(asio::ssl::host_name_verification(host));
        timeout_.expires_after(std::chrono::seconds(8));
        timeout_.async_wait([self = shared_from_this()](const asio::error_code& error) {
            if (!error && !self->finished_) {
                asio::error_code ignored;
                self->stream_.lowest_layer().cancel(ignored);
                self->finish(false, {});
            }
        });
        resolver_.async_resolve(host, port,
            [self = shared_from_this()](const asio::error_code& error, const Tcp::resolver::results_type& endpoints) {
                if (error) return self->finish(false, {});
                asio::async_connect(self->stream_.lowest_layer(), endpoints,
                    [self](const asio::error_code& connect_error, const Tcp::endpoint&) {
                        if (connect_error) return self->finish(false, {});
                        self->stream_.async_handshake(asio::ssl::stream_base::client,
                            [self](const asio::error_code& handshake_error) {
                                if (handshake_error) return self->finish(false, {});
                                self->write_request();
                            });
                    });
            });
    }

private:
    void write_request()
    {
        QString base = url_.path(QUrl::FullyEncoded);
        if (base == QStringLiteral("/")) base.clear();
        while (base.endsWith(QLatin1Char('/'))) base.chop(1);
        const QString target = base + QString::fromStdString(route_);
        const QString encoded_host = url_.host(QUrl::FullyEncoded);
        const QString host = encoded_host.contains(QLatin1Char(':'))
            ? QStringLiteral("[%1]").arg(encoded_host) : encoded_host;
        const int port = url_.port(443);
        const QString host_header = port == 443 ? host : QStringLiteral("%1:%2").arg(host).arg(port);
        const QByteArray request = QStringLiteral(
            "POST %1 HTTP/1.1\r\nHost: %2\r\nContent-Type: application/json\r\nAccept: application/json\r\n"
            "Connection: close\r\nContent-Length: %3\r\n\r\n")
            .arg(target, host_header).arg(body_.size()).toUtf8();
        request_ = request.toStdString();
        request_.append(body_);
        asio::async_write(stream_, asio::buffer(request_),
            [self = shared_from_this()](const asio::error_code& error, std::size_t) {
                if (error) return self->finish(false, {});
                self->read_headers();
            });
    }

    void read_headers()
    {
        asio::async_read_until(stream_, response_, "\r\n\r\n",
            [self = shared_from_this()](const asio::error_code& error, std::size_t) {
                if (error) return self->finish(false, {});
                std::istream input(&self->response_);
                std::string status_line;
                std::getline(input, status_line);
                std::istringstream status(status_line);
                std::string version;
                int code = 0;
                status >> version >> code;
                std::size_t content_length = 0;
                std::string header;
                while (std::getline(input, header) && header != "\r") {
                    const auto colon = header.find(':');
                    if (colon == std::string::npos) continue;
                    std::string name = header.substr(0, colon);
                    std::transform(name.begin(), name.end(), name.begin(), [](unsigned char value) {
                        return static_cast<char>(std::tolower(value));
                    });
                    if (name == "content-length") {
                        try { content_length = static_cast<std::size_t>(std::stoull(header.substr(colon + 1))); }
                        catch (...) { return self->finish(false, {}); }
                    }
                }
                if (code < 200 || code >= 300 || content_length > 512 * 1024) return self->finish(false, {});
                self->read_body(content_length);
            });
    }

    void read_body(std::size_t content_length)
    {
        const std::size_t available = response_.size();
        if (available >= content_length) return finish(true, take_body(content_length));
        asio::async_read(stream_, response_, asio::transfer_exactly(content_length - available),
            [self = shared_from_this(), content_length](const asio::error_code& error, std::size_t) {
                if (error) return self->finish(false, {});
                self->finish(true, self->take_body(content_length));
            });
    }

    std::string take_body(std::size_t content_length)
    {
        std::string body(content_length, '\0');
        if (content_length != 0) response_.sgetn(body.data(), static_cast<std::streamsize>(content_length));
        return body;
    }

    void finish(bool success, std::string response)
    {
        if (finished_) return;
        finished_ = true;
        asio::error_code ignored;
        timeout_.cancel();
        stream_.lowest_layer().close(ignored);
        auto completion = std::move(completion_);
        if (completion) completion(success, std::move(response));
    }

    Tcp::resolver resolver_;
    asio::ssl::stream<Tcp::socket> stream_;
    asio::steady_timer timeout_;
    QUrl url_;
    std::string route_;
    std::string body_;
    std::string request_;
    asio::streambuf response_{512 * 1024};
    Completion completion_;
    bool finished_{};
};

[[nodiscard]] std::string json_array(const std::vector<std::string>& values)
{
    QJsonArray array;
    for (const auto& value : values) array.append(QString::fromUtf8(value.c_str()));
    return compact_json(array);
}

} // namespace

PublicServerService::PublicServerService(settings::PreferencesService& preferences, FriendsService& friends)
    : preferences_(preferences), friends_(friends)
{
}

PublicServerService::~PublicServerService()
{
    io_.stop();
    if (worker_.joinable()) worker_.join();
}

bool PublicServerService::start()
{
    if (started_.exchange(true)) return true;
    try {
        tls_context_.set_options(asio::ssl::context::default_workarounds | asio::ssl::context::no_sslv2 |
            asio::ssl::context::no_sslv3 | asio::ssl::context::no_tlsv1 | asio::ssl::context::no_tlsv1_1);
        if (!add_windows_roots(tls_context_)) {
            started_ = false;
            return false;
        }
    } catch (...) {
        started_ = false;
        return false;
    }
    worker_ = std::thread([this] {
        asio::post(io_, [this] { tick(); schedule_tick(); });
        io_.run();
    });
    return true;
}

void PublicServerService::schedule_tick()
{
    timer_.expires_after(std::chrono::seconds(1));
    timer_.async_wait([this](const asio::error_code& error) {
        if (!error) {
            tick();
            schedule_tick();
        }
    });
}

void PublicServerService::tick()
{
    const auto configured_url = preferences_.get("network.public_server");
    const std::string configured = configured_url && *configured_url ? **configured_url : std::string{};
    if (configured != server_url_) {
        server_url_ = configured;
        ++server_generation_;
        full_sync_required_ = true;
        set_request_pending_ = false;
        pulse_pending_ = false;
        synced_friend_ids_.clear();
        synced_ips_.clear();
        jobs_.clear();
    }
    if (server_url_.empty()) return;

    auto url = QUrl(QString::fromUtf8(server_url_.c_str()).trimmed());
    if (!url.isValid() || url.scheme().compare(QStringLiteral("https"), Qt::CaseInsensitive) != 0 ||
        url.host().isEmpty() || url.hasQuery() || url.hasFragment() || !url.userName().isEmpty() ||
        !url.password().isEmpty() || url.port(-1) > 65535) return;

    const auto friend_views = friends_.friends();
    if (!friend_views) return;
    observed_friend_ids_.clear();
    for (const auto& friend_view : *friend_views) observed_friend_ids_.push_back(friend_view.record.id);
    std::sort(observed_friend_ids_.begin(), observed_friend_ids_.end());
    const std::string current_friends = json_array(observed_friend_ids_);

    observed_ips_ = local_ip_addresses();
    const std::string current_ips = json_array(observed_ips_);
    if (!request_active_ && !set_request_pending_ &&
        (full_sync_required_ || current_friends != synced_friend_ids_ || current_ips != synced_ips_)) {
        QJsonObject payload;
        payload.insert(QStringLiteral("accountId"), QString::fromStdString(friends_.account_id()));
        payload.insert(QStringLiteral("timestamp"), QDateTime::currentMSecsSinceEpoch());
        const bool update_friends = full_sync_required_ || current_friends != synced_friend_ids_;
        const bool update_ips = full_sync_required_ || current_ips != synced_ips_;
        if (update_friends) payload.insert(QStringLiteral("friends"), QJsonDocument::fromJson(QByteArray::fromStdString(current_friends)).array());
        if (update_ips) payload.insert(QStringLiteral("ips"), QJsonDocument::fromJson(QByteArray::fromStdString(current_ips)).array());
        Job job;
        job.path = "/api/set/" + QUrl::toPercentEncoding(QString::fromStdString(friends_.account_id())).toStdString();
        job.payload = compact_json(payload);
        job.friend_snapshot = current_friends;
        job.ip_snapshot = current_ips;
        job.updates_friends = update_friends;
        job.updates_ips = update_ips;
        job.full_sync = full_sync_required_;
        job.generation = server_generation_;
        set_request_pending_ = true;
        enqueue(std::move(job));
    }

    const auto now = std::chrono::steady_clock::now();
    if (!pulse_pending_ && (!request_active_ || !full_sync_required_) &&
        (last_pulse_ == std::chrono::steady_clock::time_point{} ||
            now - last_pulse_ >= std::chrono::seconds(5))) {
        QJsonObject payload;
        payload.insert(QStringLiteral("accountId"), QString::fromStdString(friends_.account_id()));
        payload.insert(QStringLiteral("timestamp"), QDateTime::currentMSecsSinceEpoch());
        Job job;
        job.path = "/api/pulse";
        job.payload = compact_json(payload);
        job.pulse = true;
        job.generation = server_generation_;
        pulse_pending_ = true;
        enqueue(std::move(job));
    }
    start_next();
}

void PublicServerService::enqueue(Job job)
{
    jobs_.push_back(std::move(job));
    start_next();
}

void PublicServerService::start_next()
{
    if (request_active_ || jobs_.empty() || server_url_.empty()) return;
    Job job = std::move(jobs_.front());
    jobs_.pop_front();
    if (job.generation != server_generation_) return start_next();
    const std::uint64_t generation = job.generation;
    const std::string request_url = server_url_;
    QUrl url(QString::fromUtf8(request_url.c_str()).trimmed());
    auto signed_body = sign_payload(preferences_, friends_, job.payload);
    if (!signed_body) {
        set_request_pending_ = false;
        pulse_pending_ = false;
        full_sync_required_ = true;
        return;
    }
    request_active_ = true;
    const std::string job_path = job.path;
    auto state = std::make_shared<Job>(std::move(job));
    auto request = std::make_shared<HttpsPost>(io_, tls_context_, std::move(url), state->path,
        std::move(*signed_body), [this, state, request_url, generation](bool success, std::string response) {
            request_active_ = false;
            if (generation != server_generation_ || request_url != server_url_) {
                start_next();
                tick();
                return;
            }
            if (state->pulse) {
                pulse_pending_ = false;
                if (success) last_pulse_ = std::chrono::steady_clock::now();
            }
            if (state->updates_friends || state->updates_ips) {
                set_request_pending_ = false;
                if (success) {
                    if (state->updates_friends) synced_friend_ids_ = state->friend_snapshot;
                    if (state->updates_ips) synced_ips_ = state->ip_snapshot;
                    if (state->full_sync) full_sync_required_ = false;
                } else {
                    full_sync_required_ = true;
                }
            }
            if (success) update_peer_cache(response);
            start_next();
            tick();
        });
    request->start();
}

void PublicServerService::update_peer_cache(std::string_view response)
{
    const QByteArray bytes(response.data(), static_cast<qsizetype>(response.size()));
    const auto document = QJsonDocument::fromJson(bytes);
    if (!document.isObject()) return;
    if (document.object().value(QStringLiteral("needsSync")).toBool()) {
        full_sync_required_ = true;
        synced_friend_ids_.clear();
        synced_ips_.clear();
    }
    const auto friends = friends_.friends();
    if (!friends) return;
    const auto cached_value = preferences_.get("network.friend_endpoints");
    QJsonObject cache;
    if (cached_value && *cached_value) {
        const auto cached_document = QJsonDocument::fromJson(QByteArray::fromStdString(**cached_value));
        if (cached_document.isObject()) cache = cached_document.object();
    }
    for (const auto& peer_value : document.object().value(QStringLiteral("peers")).toArray()) {
        const auto peer = peer_value.toObject();
        const QString id = peer.value(QStringLiteral("id")).toString();
        if (id.isEmpty()) continue;
        QJsonArray valid_ips;
        for (const auto& ip_value : peer.value(QStringLiteral("ips")).toArray()) {
            if (!ip_value.isString()) continue;
            asio::error_code error;
            const auto address = asio::ip::make_address(ip_value.toString().toStdString(), error);
            if (!error && !address.is_unspecified() && !address.is_multicast() && !address.is_loopback()) {
                valid_ips.append(ip_value);
            }
        }
        cache.insert(id, valid_ips);
    }
    const QByteArray encoded = QJsonDocument(cache).toJson(QJsonDocument::Compact);
    const std::string value(encoded.constData(), static_cast<std::size_t>(encoded.size()));
    const auto existing = cached_value && *cached_value ? **cached_value : std::string{};
    if (value != existing) (void)preferences_.set("network.friend_endpoints", value);
}

} // namespace local_team::network
