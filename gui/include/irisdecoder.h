// SPDX-License-Identifier: LicenseRef-AGPL-3.0-only-OpenSSL
#pragma once

#include <QDir>
#include <QFile>
#include <QFileInfo>
#include <QStringList>
#include <chiaki/ffmpegdecoder.h>

namespace IrisDecoder
{
enum class Device { Unavailable, Iris, Sm8250 };

inline Device detect(const QDir &videoClass = QDir("/sys/class/video4linux"), const QDir &devices = QDir("/dev"))
{
    for (const QString &node : videoClass.entryList({"video*"}, QDir::Dirs)) {
        QFile name(videoClass.filePath(node + "/name"));
        if (!name.open(QIODevice::ReadOnly) || name.readAll().trimmed() != "qcom-iris-decoder")
            continue;
        const QFileInfo device(devices.filePath(node));
        if (!device.isReadable() || !device.isWritable())
            continue;

        // Flatpak can hide /sys/firmware, including the of_node symlink target.
        QFile uevent(videoClass.filePath(node + "/device/uevent"));
        if (uevent.open(QIODevice::ReadOnly)
                && uevent.readAll().split('\n').contains("OF_COMPATIBLE_0=qcom,sm8250-venus"))
            return Device::Sm8250;
        QFile compatible(videoClass.filePath(node + "/device/of_node/compatible"));
        if (compatible.open(QIODevice::ReadOnly)
                && compatible.readAll().split('\0').contains("qcom,sm8250-venus"))
            return Device::Sm8250;
        return Device::Iris;
    }
    return Device::Unavailable;
}

inline QStringList candidates(const QStringList &decoders, ChiakiCodec codec)
{
    QStringList order;
    if (decoders.contains("vaapi"))
        order.append("vaapi");
    if (decoders.contains("v4l2m2m") && chiaki_ffmpeg_decoder_v4l2m2m_available(codec))
        order.append("v4l2m2m");
    order.append(QString()); // Software decoding
    return order;
}
}
