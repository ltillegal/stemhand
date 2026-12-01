#pragma once

#include <QString>
#include <QStringList>
#include <QVector>

#include <atomic>
#include <functional>
#include <memory>

namespace stemhand {

// htdemucs (Hybrid Transformer Demucs) driver: 7.8 s segments, four stems.
// The chunking and crossfading live in WaveformSeparator; this class only
// supplies the model's contract and keeps the constants other code refers to.
class HtdemucsSeparator
{
public:
    static constexpr int kSampleRate = 44100;
    static constexpr int kSegment = 343980;
    static constexpr int kOverlap = kSegment / 4;
    static constexpr int kStems = 4;
    static constexpr int kChannels = 2;

    static QStringList stemNames();

    HtdemucsSeparator();
    ~HtdemucsSeparator();

    HtdemucsSeparator(const HtdemucsSeparator &) = delete;
    HtdemucsSeparator &operator=(const HtdemucsSeparator &) = delete;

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
