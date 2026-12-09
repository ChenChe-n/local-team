#pragma once

#include <QString>
#include <QWidget>

class QLabel;
class QLineEdit;
class QPushButton;

namespace local_team::settings { class PreferencesService; }

namespace local_team::ui {

/// @brief Displays and updates the local account identity and profile.
class AccountSettingsPage final : public QWidget {
public:
    /// @brief Builds the account profile and identity controls.
    explicit AccountSettingsPage(settings::PreferencesService& preferences,
        QString profile_directory, QWidget* parent = nullptr);

    /// @brief Loads profile data and creates an identity when one does not exist.
    void initialize();

private:
    void choose_avatar();
    void begin_nickname_edit();
    void save_nickname();
    void copy_public_key();
    void confirm_reset_identity();
    void set_status(QString message);
    void update_avatar(const QString& path);

    settings::PreferencesService& preferences_;
    QString profile_directory_;
    QPushButton* avatar_button_{};
    QPushButton* nickname_button_{};
    QLineEdit* nickname_editor_{};
    QLabel* account_id_label_{};
    QLabel* status_label_{};
    QPushButton* copy_public_key_button_{};
    QPushButton* reset_identity_button_{};
    QString avatar_path_;
    QString public_key_base64_;
    bool initialized_{};
};

} // namespace local_team::ui
