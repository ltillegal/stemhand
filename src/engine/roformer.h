#pragma once

#include <QString>
#include <QStringList>
#include <QVector>

#include <atomic>
#include <functional>
#include <memory>

namespace stemhand {

// Mel-Band RoFormer (vocals): 8.0 s segments, two outputs — vocals and "other",
// where other is the mixture minus the extracted vocals.
//
// The exported graph takes a raw stereo waveform and returns the stems, with the
// mel-band STFT and its inverse already inside, so the driver is the same
// chunk-and-crossfade machinery as htdemucs with different numbers.
class RoformerSeparator
{
public:
    static constexpr int kSampleRate = 44100;
    static constexpr int kSegment = 352800; // exactly 8.0 s, fixed by the export
    static constexpr int kOverlap = kSegment / 4;
    static constexpr int kStems = 2;
    static constexpr int kChannels = 2;

    static QStringList stemNames();

    RoformerSeparator();
    ~RoformerSeparator();

    RoformerSeparator(const RoformerSeparator &) = delete;
    RoformerSeparator &operator=(const RoformerSeparator &) = delete;

    bool load(const QString &modelPath, int threads, QString *error);

    bool separate(const QVector<float> &interleaved, const QString &outputDir,
                  const QString &baseName, QString *error,
                  const std::function<void(int, int)> &progress = {},
                  const std::atomic_bool *cancel = nullptr);

private:
    struct Impl;
    std::unique_ptr<Impl> m_impl;
};

} // namespace stemhand
