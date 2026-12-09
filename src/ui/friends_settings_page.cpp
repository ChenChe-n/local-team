#include "friends_settings_page.hpp"

#include <QColor>
#include <QDialog>
#include <QHBoxLayout>
#include <QLabel>
#include <QLineEdit>
#include <QPushButton>
#include <QMessageBox>
#include <QScrollArea>
#include <QTimer>
#include <QVBoxLayout>

#include <algorithm>
#include <string>

namespace local_team::ui {
namespace {

[[nodiscard]] QString dialog_style(QWidget* parent)
{
    QWidget* root = parent->window()->findChild<QWidget*>(QStringLiteral("root"));
    const auto color = [root](const char* property, const QString& fallback) {
        if (root == nullptr) return fallback;
        const QString value = root->property(property).toString();
        return value.isEmpty() ? fallback : value;
    };
    const QString surface = color("themeSurfaceColor", QStringLiteral("#F3F3F3"));
    const QString text = color("themeTextColor", QStringLiteral("#202020"));
    const QString accent = color("themeAccentColor", QStringLiteral("#0F6CBD"));
    const QString border = color("themeDividerColor", QStringLiteral("#D1D1D1"));
    const QString hover = color("themeHoverColor", QStringLiteral("#E8E8E8"));
    return QStringLiteral(R"(
        QDialog { background-color: %1; color: %2; }
        QLineEdit { color: %2; background-color: %1; border: 1px solid %4;
            border-radius: 5px; padding: 6px 8px; selection-background-color: %3; }
        QPushButton { color: %2; background-color: %1; border: 1px solid %4;
            border-radius: 5px; padding: 6px 12px; outline: none; }
        QPushButton:hover { background-color: %5; }
        QPushButton:focus { outline: none; }
    )").arg(surface, text, accent, border, hover);
}

[[nodiscard]] QString elapsed_text(std::int64_t seconds)
{
    if (seconds < 60) return QStringLiteral("%1s").arg(seconds);
    if (seconds < 3600) return QStringLiteral("%1m").arg(seconds / 60);
    if (seconds < 86400) return QStringLiteral("%1h").arg(seconds / 3600);
    return QStringLiteral("%1d").arg(seconds / 86400);
}

[[nodiscard]] QWidget* make_friend_row(const network::FriendView& friend_view,
    network::FriendsService& friends, QWidget* parent)
{
    auto* row = new QWidget(parent);
    row->setObjectName(QStringLiteral("friendRow"));
    auto* layout = new QHBoxLayout(row);
    layout->setContentsMargins(8, 7, 6, 7);
    layout->setSpacing(9);

    QColor state_color;
    QString state_text;
    switch (friend_view.presence) {
    case network::Presence::online: state_color = QColor(QStringLiteral("#2E9B57")); state_text = QStringLiteral("在线"); break;
    case network::Presence::offline: state_color = QColor(QStringLiteral("#8A8A8A")); state_text = QStringLiteral("离线"); break;
    case network::Presence::unknown: state_color = QColor(QStringLiteral("#D99A28")); state_text = QStringLiteral("未知"); break;
    }
    auto* name = new QLabel(QString::fromUtf8(friend_view.record.nickname.c_str()), row);
    if (name->text().isEmpty()) name->setText(QString::fromStdString(friend_view.record.id).left(12));
    name->setObjectName(QStringLiteral("friendName"));
    auto* state = new QLabel(QStringLiteral("● %1").arg(state_text), row);
    state->setObjectName(QStringLiteral("friendState"));
    state->setStyleSheet(QStringLiteral("color: %1;").arg(state_color.name()));
    auto* duration = new QLabel(elapsed_text(friend_view.duration_seconds), row);
    duration->setObjectName(QStringLiteral("friendDuration"));
    duration->setMinimumWidth(38);
    duration->setToolTip(friend_view.operations.empty()
        ? QString() : QString::fromUtf8(friend_view.operations.front().c_str()));
    auto* remove = new QPushButton(QStringLiteral("删除"), row);
    remove->setObjectName(QStringLiteral("friendRemove"));
    remove->setFlat(true);
    remove->setCursor(Qt::PointingHandCursor);
    const std::string id = friend_view.record.id;
    QObject::connect(remove, &QPushButton::clicked, row, [&friends, id, row] {
        if (friends.remove_friend(id)) row->deleteLater();
    });
    layout->addWidget(name, 1);
    layout->addWidget(state);
    layout->addWidget(duration);
    layout->addWidget(remove);
    return row;
}

} // namespace

FriendsSettingsPage::FriendsSettingsPage(network::FriendsService& friends, QWidget* parent)
    : QWidget(parent), friends_(friends)
{
    auto* layout = new QVBoxLayout(this);
    layout->setContentsMargins(0, 4, 4, 4);
    layout->setSpacing(10);
    auto* controls = new QHBoxLayout;
    search_ = new QLineEdit(this);
    search_->setObjectName(QStringLiteral("friendSearch"));
    search_->setPlaceholderText(QStringLiteral("昵称或 ID"));
    auto* add = new QPushButton(QStringLiteral("添加"), this);
    add->setObjectName(QStringLiteral("friendAdd"));
    controls->addWidget(search_, 1);
    controls->addWidget(add);
    layout->addLayout(controls);

    auto* scroll = new QScrollArea(this);
    scroll->setWidgetResizable(true);
    scroll->setFrameShape(QFrame::NoFrame);
    scroll->setHorizontalScrollBarPolicy(Qt::ScrollBarAlwaysOff);
    auto* content = new QWidget(scroll);
    rows_layout_ = new QVBoxLayout(content);
    rows_layout_->setContentsMargins(0, 2, 0, 2);
    rows_layout_->setSpacing(4);
    rows_layout_->addStretch();
    scroll->setWidget(content);
    layout->addWidget(scroll, 1);

    connect(add, &QPushButton::clicked, this, &FriendsSettingsPage::add_friend);
    connect(search_, &QLineEdit::textChanged, this, [this] { refresh(); });
    auto* timer = new QTimer(this);
    timer->setInterval(1000);
    connect(timer, &QTimer::timeout, this, &FriendsSettingsPage::refresh);
    timer->start();
    refresh();
}

void FriendsSettingsPage::refresh()
{
    const auto result = friends_.friends();
    if (result) rebuild_rows(*result);
}

void FriendsSettingsPage::rebuild_rows(const std::vector<network::FriendView>& friends)
{
    while (rows_layout_->count() > 1) {
        auto* item = rows_layout_->takeAt(0);
        if (item->widget() != nullptr) item->widget()->deleteLater();
        delete item;
    }
    const QString filter = search_->text().trimmed();
    for (const auto& friend_view : friends) {
        const QString nickname = QString::fromUtf8(friend_view.record.nickname.c_str());
        const QString id = QString::fromStdString(friend_view.record.id);
        if (!filter.isEmpty() && !nickname.contains(filter, Qt::CaseInsensitive) &&
            !id.startsWith(filter, Qt::CaseInsensitive)) continue;
        rows_layout_->insertWidget(rows_layout_->count() - 1,
            make_friend_row(friend_view, friends_, this));
    }
}

void FriendsSettingsPage::add_friend()
{
    QDialog dialog(this);
    dialog.setWindowTitle(QStringLiteral("添加好友"));
    dialog.setMinimumWidth(380);
    dialog.setStyleSheet(dialog_style(this));
    auto* layout = new QVBoxLayout(&dialog);
    auto* nickname = new QLineEdit(&dialog);
    nickname->setPlaceholderText(QStringLiteral("昵称（可选）"));
    auto* public_key = new QLineEdit(&dialog);
    public_key->setPlaceholderText(QStringLiteral("粘贴完整公钥 Base64"));
    public_key->setClearButtonEnabled(true);
    layout->addWidget(nickname);
    layout->addWidget(public_key);
    auto* buttons = new QHBoxLayout;
    buttons->addStretch();
    auto* cancel = new QPushButton(QStringLiteral("取消"), &dialog);
    auto* confirm = new QPushButton(QStringLiteral("添加"), &dialog);
    cancel->setAutoDefault(false);
    confirm->setAutoDefault(false);
    buttons->addWidget(cancel);
    buttons->addWidget(confirm);
    layout->addLayout(buttons);
    connect(cancel, &QPushButton::clicked, &dialog, &QDialog::reject);
    connect(confirm, &QPushButton::clicked, &dialog, &QDialog::accept);
    if (dialog.exec() != QDialog::Accepted) return;
    const auto result = friends_.add_friend(public_key->text().trimmed().toStdString(), nickname->text().trimmed().toStdString());
    if (!result) {
        QMessageBox message(this);
        message.setWindowTitle(QStringLiteral("添加好友"));
        message.setText(QString::fromUtf8(result.error().c_str()));
        message.setStyleSheet(dialog_style(this));
        message.exec();
        return;
    }
    refresh();
}

} // namespace local_team::ui
