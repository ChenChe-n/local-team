#include "image_file.hpp"

extern "C" {
#include <libavcodec/avcodec.h>
#include <libavformat/avformat.h>
#include <libavutil/error.h>
#include <libavutil/frame.h>
#include <libswscale/swscale.h>
}

#include <array>
#include <cstdint>
#include <memory>

namespace local_team::media {
namespace {

constexpr int max_image_dimension = 16'384;
constexpr std::int64_t max_image_pixels = 100'000'000;

struct FormatCloser final {
    void operator()(AVFormatContext* context) const noexcept { avformat_close_input(&context); }
};
struct CodecCloser final {
    void operator()(AVCodecContext* context) const noexcept { avcodec_free_context(&context); }
};
struct FrameCloser final {
    void operator()(AVFrame* frame) const noexcept { av_frame_free(&frame); }
};
struct PacketCloser final {
    void operator()(AVPacket* packet) const noexcept { av_packet_free(&packet); }
};
struct ScaleCloser final {
    void operator()(SwsContext* context) const noexcept { sws_freeContext(context); }
};

using FormatPtr = std::unique_ptr<AVFormatContext, FormatCloser>;
using CodecPtr = std::unique_ptr<AVCodecContext, CodecCloser>;
using FramePtr = std::unique_ptr<AVFrame, FrameCloser>;
using PacketPtr = std::unique_ptr<AVPacket, PacketCloser>;
using ScalePtr = std::unique_ptr<SwsContext, ScaleCloser>;

[[nodiscard]] QString ffmpeg_error(int code)
{
    std::array<char, AV_ERROR_MAX_STRING_SIZE> message{};
    av_strerror(code, message.data(), message.size());
    return QString::fromUtf8(message.data());
}

[[nodiscard]] bool valid_dimensions(int width, int height)
{
    return width > 0 && height > 0 && width <= max_image_dimension &&
        height <= max_image_dimension && static_cast<std::int64_t>(width) * height <= max_image_pixels;
}

[[nodiscard]] std::expected<QImage, QString> receive_image(
    AVCodecContext* decoder, AVFrame* decoded, AVPacket* packet)
{
    int result = avcodec_send_packet(decoder, packet);
    if (result < 0 && result != AVERROR(EAGAIN) && result != AVERROR_EOF) {
        return std::unexpected(QStringLiteral("图片解码失败：%1").arg(ffmpeg_error(result)));
    }

    result = avcodec_receive_frame(decoder, decoded);
    if (result == AVERROR(EAGAIN) || result == AVERROR_EOF) {
        return std::unexpected(QString());
    }
    if (result < 0) {
        return std::unexpected(QStringLiteral("图片解码失败：%1").arg(ffmpeg_error(result)));
    }
    if (!valid_dimensions(decoded->width, decoded->height)) {
        return std::unexpected(QStringLiteral("图片尺寸超出允许范围。"));
    }

    QImage image(decoded->width, decoded->height, QImage::Format_RGBA8888);
    if (image.isNull()) {
        return std::unexpected(QStringLiteral("无法分配图片内存。"));
    }
    ScalePtr scaler(sws_getContext(decoded->width, decoded->height,
        static_cast<AVPixelFormat>(decoded->format), decoded->width, decoded->height,
        AV_PIX_FMT_RGBA, SWS_BICUBIC, nullptr, nullptr, nullptr));
    if (!scaler) {
        return std::unexpected(QStringLiteral("无法初始化图片格式转换。"));
    }

    std::array<std::uint8_t*, 4> destination{image.bits(), nullptr, nullptr, nullptr};
    std::array<int, 4> destination_stride{static_cast<int>(image.bytesPerLine()), 0, 0, 0};
    const int rows = sws_scale(scaler.get(), decoded->data, decoded->linesize, 0,
        decoded->height, destination.data(), destination_stride.data());
    if (rows != decoded->height) {
        return std::unexpected(QStringLiteral("图片像素格式转换失败。"));
    }
    return image;
}

} // namespace

std::expected<QImage, QString> decode_image(const QString& path)
{
    AVFormatContext* raw_format = nullptr;
    const QByteArray encoded_path = path.toUtf8();
    int result = avformat_open_input(&raw_format, encoded_path.constData(), nullptr, nullptr);
    if (result < 0) {
        return std::unexpected(QStringLiteral("无法打开图片：%1").arg(ffmpeg_error(result)));
    }
    FormatPtr format(raw_format);

    result = avformat_find_stream_info(format.get(), nullptr);
    if (result < 0) {
        return std::unexpected(QStringLiteral("无法读取图片信息：%1").arg(ffmpeg_error(result)));
    }
    const int stream_index = av_find_best_stream(format.get(), AVMEDIA_TYPE_VIDEO, -1, -1, nullptr, 0);
    if (stream_index < 0) {
        return std::unexpected(QStringLiteral("文件中没有可解码的图片：%1").arg(ffmpeg_error(stream_index)));
    }

    const AVCodecParameters* parameters = format->streams[stream_index]->codecpar;
    const AVCodec* decoder = avcodec_find_decoder(parameters->codec_id);
    if (decoder == nullptr) {
        return std::unexpected(QStringLiteral("FFmpeg 不支持此图片编码。"));
    }
    CodecPtr codec(avcodec_alloc_context3(decoder));
    if (!codec) {
        return std::unexpected(QStringLiteral("无法创建图片解码器。"));
    }
    result = avcodec_parameters_to_context(codec.get(), parameters);
    if (result >= 0) result = avcodec_open2(codec.get(), decoder, nullptr);
    if (result < 0) {
        return std::unexpected(QStringLiteral("无法启动图片解码器：%1").arg(ffmpeg_error(result)));
    }

    FramePtr frame(av_frame_alloc());
    PacketPtr packet(av_packet_alloc());
    if (!frame || !packet) {
        return std::unexpected(QStringLiteral("无法分配图片解码资源。"));
    }

    while (av_read_frame(format.get(), packet.get()) >= 0) {
        if (packet->stream_index == stream_index) {
            auto image = receive_image(codec.get(), frame.get(), packet.get());
            if (image) return image;
            if (!image.error().isEmpty()) return image;
        }
        av_packet_unref(packet.get());
    }

    auto image = receive_image(codec.get(), frame.get(), nullptr);
    if (image) return image;
    if (!image.error().isEmpty()) return image;
    return std::unexpected(QStringLiteral("图片中没有可解码的画面。"));
}

std::expected<QByteArray, QString> encode_png(const QImage& source)
{
    if (source.isNull() || !valid_dimensions(source.width(), source.height())) {
        return std::unexpected(QStringLiteral("图片为空或尺寸超出允许范围。"));
    }

    const AVCodec* encoder = avcodec_find_encoder(AV_CODEC_ID_PNG);
    if (encoder == nullptr) {
        return std::unexpected(QStringLiteral("FFmpeg PNG 编码器不可用；请启用 FFmpeg zlib 功能。"));
    }
    CodecPtr codec(avcodec_alloc_context3(encoder));
    if (!codec) {
        return std::unexpected(QStringLiteral("无法创建 PNG 编码器。"));
    }

    codec->width = source.width();
    codec->height = source.height();
    codec->time_base = AVRational{1, 1};
    codec->pix_fmt = AV_PIX_FMT_RGBA;
    int result = avcodec_open2(codec.get(), encoder, nullptr);
    if (result < 0) {
        return std::unexpected(QStringLiteral("无法启动 PNG 编码器：%1").arg(ffmpeg_error(result)));
    }

    FramePtr frame(av_frame_alloc());
    if (!frame) {
        return std::unexpected(QStringLiteral("无法分配 PNG 编码帧。"));
    }
    frame->format = codec->pix_fmt;
    frame->width = codec->width;
    frame->height = codec->height;
    frame->pts = 0;
    result = av_frame_get_buffer(frame.get(), 0);
    if (result < 0) {
        return std::unexpected(QStringLiteral("无法分配 PNG 像素缓冲区：%1").arg(ffmpeg_error(result)));
    }

    const QImage image = source.convertToFormat(QImage::Format_RGBA8888);
    ScalePtr scaler(sws_getContext(image.width(), image.height(), AV_PIX_FMT_RGBA,
        image.width(), image.height(), codec->pix_fmt, SWS_BICUBIC, nullptr, nullptr, nullptr));
    if (!scaler) {
        return std::unexpected(QStringLiteral("无法初始化 PNG 像素格式转换。"));
    }
    std::array<const std::uint8_t*, 4> source_planes{image.constBits(), nullptr, nullptr, nullptr};
    std::array<int, 4> source_stride{static_cast<int>(image.bytesPerLine()), 0, 0, 0};
    result = sws_scale(scaler.get(), source_planes.data(), source_stride.data(), 0,
        image.height(), frame->data, frame->linesize);
    if (result != image.height()) {
        return std::unexpected(QStringLiteral("PNG 像素格式转换失败。"));
    }

    result = avcodec_send_frame(codec.get(), frame.get());
    if (result < 0) {
        return std::unexpected(QStringLiteral("PNG 编码失败：%1").arg(ffmpeg_error(result)));
    }
    PacketPtr packet(av_packet_alloc());
    if (!packet) {
        return std::unexpected(QStringLiteral("无法分配 PNG 编码数据包。"));
    }
    result = avcodec_receive_packet(codec.get(), packet.get());
    if (result < 0) {
        return std::unexpected(QStringLiteral("无法读取 PNG 编码结果：%1").arg(ffmpeg_error(result)));
    }
    return QByteArray(reinterpret_cast<const char*>(packet->data), packet->size);
}

} // namespace local_team::media
