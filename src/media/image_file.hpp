#pragma once

#include <QByteArray>
#include <QImage>
#include <QString>

#include <expected>

namespace local_team::media {

/// @brief 使用 FFmpeg 解码图片文件。
/// @param path 图片文件路径。
/// @return 解码后的 RGBA 图片，或可读错误信息。
[[nodiscard]] std::expected<QImage, QString> decode_image(const QString& path);

/// @brief 将解码图片编码为 PNG。
/// @param image 要编码的图片。
/// @return PNG 文件内容，或可读错误信息。
[[nodiscard]] std::expected<QByteArray, QString> encode_png(const QImage& image);

} // namespace local_team::media
