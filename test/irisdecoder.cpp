// SPDX-License-Identifier: LicenseRef-AGPL-3.0-only-OpenSSL

#include "irisdecoder.h"
#include <QTemporaryDir>

int main()
{
    QTemporaryDir root;
    QDir sys(root.filePath("video4linux"));
    QDir dev(root.filePath("dev"));
    if (!root.isValid() || !sys.mkpath("video0") || !sys.mkpath("video42") || !dev.mkpath("."))
        qFatal("Failed to create a temporary video device tree");

    QFile camera(sys.filePath("video0/name"));
    QFile cameraDevice(dev.filePath("video0"));
    if (!camera.open(QIODevice::WriteOnly) || camera.write("USB Camera\n") < 0
            || !cameraDevice.open(QIODevice::ReadWrite))
        qFatal("Failed to create camera fixture");
    camera.close();
    if (IrisDecoder::detect(sys, dev) != IrisDecoder::Device::Unavailable)
        qFatal("An unrelated camera must not change decoder selection");

    QFile iris(sys.filePath("video42/name"));
    if (!iris.open(QIODevice::WriteOnly) || iris.write("qcom-iris-decoder\n") < 0)
        qFatal("Failed to create Iris fixture");
    iris.close();
    if (IrisDecoder::detect(sys, dev) != IrisDecoder::Device::Unavailable)
        qFatal("An Iris node outside the sandbox must not count as available");
    QFile device(dev.filePath("video42"));
    if (!device.open(QIODevice::ReadWrite) || IrisDecoder::detect(sys, dev) != IrisDecoder::Device::Iris)
        qFatal("Failed to detect the accessible Iris node");

    if (!sys.mkpath("video42/device"))
        qFatal("Failed to create platform device fixture");
    QFile event(sys.filePath("video42/device/uevent"));
    if (!event.open(QIODevice::WriteOnly) || event.write("DRIVER=qcom-iris\nOF_COMPATIBLE_0=qcom,sm8250-venus\n") < 0)
        qFatal("Failed to create SM8250 fixture");
    event.close();
    if (IrisDecoder::detect(sys, dev) != IrisDecoder::Device::Sm8250)
        qFatal("Failed to identify SM8250 Iris");

    if (!event.remove() || !sys.mkpath("video42/device/of_node"))
        qFatal("Failed to prepare device tree fixture");
    QFile compatible(sys.filePath("video42/device/of_node/compatible"));
    if (!compatible.open(QIODevice::WriteOnly) || compatible.write(QByteArrayLiteral("qcom,sm8250-venus\0")) < 0)
        qFatal("Failed to write device tree fixture");
    compatible.close();
    if (IrisDecoder::detect(sys, dev) != IrisDecoder::Device::Sm8250)
        qFatal("Failed to identify SM8250 via the device tree");

    const QStringList decoders = {"vulkan", "v4l2m2m", "vaapi"};
    for (ChiakiCodec codec : {CHIAKI_CODEC_H264, CHIAKI_CODEC_H265}) {
        QStringList expected = {QString()};
        if (chiaki_ffmpeg_decoder_v4l2m2m_available(codec))
            expected.prepend("v4l2m2m");
        if (IrisDecoder::candidates({"v4l2m2m"}, codec) != expected)
            qFatal("Wrong fallback order without VA-API");
        expected.prepend("vaapi");
        if (IrisDecoder::candidates(decoders, codec) != expected)
            qFatal("Wrong SDR decoder order");
    }
    if (IrisDecoder::candidates(decoders, CHIAKI_CODEC_H265_HDR) != QStringList{"vaapi", QString()}
            || IrisDecoder::candidates({}, CHIAKI_CODEC_H264) != QStringList{QString()})
        qFatal("Invalid HDR or software fallback");
    return 0;
}
