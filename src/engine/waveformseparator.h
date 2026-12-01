#pragma once

#include <QString>
#include <QStringList>
#include <QVector>

#include <atomic>
#include <functional>
#include <memory>

namespace stemhand {

// Everything that varies between waveform-in/waveform-out separators.
//
// Both open models we drive (htdemucs, Mel-Band RoFormer) take one fixed-length
// stereo segment and return a fixed number of sources; the chunking, overlap,
// normalisation and streaming are identical. The export pins the segment length,
// so it is a property of the model, not a tuning knob.
struct SeparatorSpec {
    int sampleRate = 44100;
    int segment = 343980;
    int overlap = 85995;
    int stems = 4;
    int channels = 2;
    QStringList stemNames;
    QString inputName;  // tensor name in the exported graph
    QString outputName; // tensor name out of it
};

// Runs a separator graph over a whole track.
//
// The graph accepts exactly `segment` samples and nothing else, so the track is
// cut into overlapping segments, each one processed, and the results are
// crossfaded back together. Stems are streamed to disk: memory stays bounded by
// one segment instead of by the length of the track.
class WaveformSeparator
{
public:
    explicit WaveformSeparator(SeparatorSpec spec);
    ~WaveformSeparator();

    WaveformSeparator(const WaveformSeparator &) = delete;
    WaveformSeparator &operator=(const WaveformSeparator &) = delete;

    const SeparatorSpec &spec() const { return m_spec; }

    bool load(const QString &modelPath, int threads, QString *error);

    bool separate(const QVector<float> &interleaved, const QString &outputDir,
                  const QString &baseName, QString *error,
                  const std::function<void(int, int)> &progress = {},
                  const std::atomic_bool *cancel = nullptr);

private:
    struct Impl;
    SeparatorSpec m_spec;
    std::unique_ptr<Impl> m_impl;
};

} // namespace stemhand
