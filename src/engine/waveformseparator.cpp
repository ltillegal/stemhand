#include "waveformseparator.h"

#include "wavwriter.h"

#include <QDir>
#include <QFile>
#include <QFileInfo>

#include <algorithm>
#include <array>
#include <cmath>
#include <cstring>
#include <numbers>
#include <vector>

#ifdef STEMHAND_HAVE_ONNXRUNTIME
#include <onnxruntime_cxx_api.h>
#endif

namespace stemhand {

struct WaveformSeparator::Impl
{
    std::vector<float> weight;   // segment-length ramp window
    std::vector<float> accum;    // m_spec.stems * m_spec.channels * m_spec.segment
    std::vector<double> weightSum;
    bool loaded = false;

#ifdef STEMHAND_HAVE_ONNXRUNTIME
    Ort::Env env{ORT_LOGGING_LEVEL_WARNING, "stemhand"};
    std::unique_ptr<Ort::Session> session;
#endif
};

WaveformSeparator::WaveformSeparator(SeparatorSpec spec)
    : m_spec(std::move(spec))
    , m_impl(std::make_unique<Impl>())
{
    m_impl->weight.assign(static_cast<size_t>(m_spec.segment), 1.0f);
    m_impl->accum.assign(static_cast<size_t>(m_spec.stems) * m_spec.channels * m_spec.segment,
                         0.0f);
    m_impl->weightSum.assign(static_cast<size_t>(m_spec.segment), 0.0);
}

WaveformSeparator::~WaveformSeparator() = default;

bool WaveformSeparator::load(const QString &modelPath, int threads, QString *error)
{
#ifdef STEMHAND_HAVE_ONNXRUNTIME
    if (!QFileInfo::exists(modelPath)) {
        if (error)
            *error = QStringLiteral("model file does not exist: %1").arg(modelPath);
        return false;
    }

    try {
        Ort::SessionOptions options;
        options.SetIntraOpNumThreads(std::max(1, threads));
        options.SetInterOpNumThreads(1);
        options.SetGraphOptimizationLevel(GraphOptimizationLevel::ORT_ENABLE_ALL);
        m_impl->session = std::make_unique<Ort::Session>(
            m_impl->env, modelPath.toUtf8().constData(), options);

        // A graph loaded under the wrong driver would otherwise surface as an
        // obscure ORT error mid-processing, or worse, as a read past the name
        // vector. Fail at load time with the names that are actually there.
        if (m_spec.inputName.isEmpty() || m_spec.outputName.isEmpty()) {
            if (error)
                *error = QStringLiteral("separator spec has no tensor names");
            return false;
        }
        std::vector<QString> present;
        Ort::AllocatorWithDefaultOptions allocator;
        for (size_t i = 0; i < m_impl->session->GetInputCount(); ++i)
            present.emplace_back(m_impl->session->GetInputNameAllocated(i, allocator).get());
        if (std::find(present.begin(), present.end(), m_spec.inputName) == present.end()) {
            if (error) {
                *error = QStringLiteral("graph has no input named \"%1\" (found \"%2\")")
                             .arg(m_spec.inputName, present.empty() ? QString()
                                                                    : present.front());
            }
            return false;
        }

        m_impl->loaded = true;
        return true;
    } catch (const Ort::Exception &exception) {
        if (error)
            *error = QStringLiteral("ONNX Runtime: %1").arg(QString::fromUtf8(exception.what()));
        return false;
    }
#else
    Q_UNUSED(modelPath)
    Q_UNUSED(threads)
    if (error)
        *error = QStringLiteral("this build has no ONNX Runtime support");
    return false;
#endif
}

bool WaveformSeparator::separate(const QVector<float> &interleaved, const QString &outputDir,
                                 const QString &baseName, QString *error,
                                 const std::function<void(int, int)> &progress,
                                 const std::atomic_bool *cancel)
{
#ifdef STEMHAND_HAVE_ONNXRUNTIME
    if (!m_impl->loaded) {
        if (error)
            *error = QStringLiteral("model is not loaded");
        return false;
    }

    const qint64 frames = interleaved.size() / m_spec.channels;
    if (frames < m_spec.sampleRate) {
        if (error)
            *error = QStringLiteral("input is shorter than a second");
        return false;
    }

    // Per-channel statistics over the whole track, as Demucs does before the
    // model and undoes after it.
    // std::vector, not VLA: the channel count is a runtime value now, and a
    // variable-length array is a GCC extension that strict builds reject.
    std::vector<double> mean(static_cast<size_t>(m_spec.channels), 0.0);
    std::vector<double> variance(static_cast<size_t>(m_spec.channels), 0.0);
    for (qint64 i = 0; i < frames; ++i) {
        for (int c = 0; c < m_spec.channels; ++c)
            mean[c] += interleaved[i * m_spec.channels + c];
    }
    for (int c = 0; c < m_spec.channels; ++c)
        mean[c] /= static_cast<double>(frames);
    for (qint64 i = 0; i < frames; ++i) {
        for (int c = 0; c < m_spec.channels; ++c) {
            const double delta = interleaved[i * m_spec.channels + c] - mean[c];
            variance[c] += delta * delta;
        }
    }

    std::vector<double> deviation(static_cast<size_t>(m_spec.channels), 0.0);
    for (int c = 0; c < m_spec.channels; ++c) {
        deviation[c] = std::sqrt(variance[c] / static_cast<double>(frames)) + 1e-8;
        if (deviation[c] < 1e-6)
            deviation[c] = 1e-6;
    }

    std::vector<int> starts;
    const int hop = m_spec.segment - m_spec.overlap;
    for (int start = 0;; start += hop) {
        starts.push_back(start);
        if (start + m_spec.segment >= frames)
            break;
    }

    if (!QDir().mkpath(outputDir)) {
        if (error)
            *error = QStringLiteral("cannot create %1").arg(outputDir);
        return false;
    }

    const QStringList names = m_spec.stemNames;
    std::vector<std::unique_ptr<WavWriter>> writers;
    for (int stem = 0; stem < m_spec.stems; ++stem) {
        auto writer = std::make_unique<WavWriter>();
        const QString path = outputDir + QLatin1Char('/') + baseName + QLatin1Char('_')
            + names.at(stem) + QStringLiteral(".wav");
        if (!writer->open(path, m_spec.channels, m_spec.sampleRate, frames, error))
            return false;
        writers.push_back(std::move(writer));
    }

    const Ort::MemoryInfo memory =
        Ort::MemoryInfo::CreateCpu(OrtArenaAllocator, OrtMemTypeDefault);
    const std::array<int64_t, 3> inputShape{1, m_spec.channels, m_spec.segment};
    std::vector<float> chunk(static_cast<size_t>(m_spec.channels) * m_spec.segment);
    // Sized for a whole segment: the last flush can cover more than one hop.
    std::vector<float> flushBuffer(static_cast<size_t>(m_spec.channels) * m_spec.segment);
    std::fill(m_impl->accum.begin(), m_impl->accum.end(), 0.0f);
    std::fill(m_impl->weightSum.begin(), m_impl->weightSum.end(), 0.0);

    int windowStart = 0; // first sample still open for contributions

    auto flushUntil = [&](int limit) -> bool {
        const int count = std::min(limit, static_cast<int>(frames)) - windowStart;
        if (count <= 0)
            return true;

        for (int stem = 0; stem < m_spec.stems; ++stem) {
            for (int c = 0; c < m_spec.channels; ++c) {
                const float *source =
                    m_impl->accum.data() + (static_cast<size_t>(stem) * m_spec.channels + c) * m_spec.segment;
                // The buffers are shifted on every flush, so index 0 is the
                // first open sample: indices are relative, not windowStart + i.
                for (int i = 0; i < count; ++i) {
                    const double weight = m_impl->weightSum[i];
                    const double normalised = weight > 1e-8 ? source[i] / weight : 0.0;
                    flushBuffer[static_cast<size_t>(i) * m_spec.channels + c] =
                        static_cast<float>(normalised * deviation[c] + mean[c]);
                }
            }
            if (!writers[stem]->write(flushBuffer.data(), count, error))
                return false;
        }

        // Slide the open window forward.
        const int remaining = m_spec.segment - count;
        for (int stem = 0; stem < m_spec.stems; ++stem) {
            for (int c = 0; c < m_spec.channels; ++c) {
                float *base =
                    m_impl->accum.data() + (static_cast<size_t>(stem) * m_spec.channels + c) * m_spec.segment;
                std::memmove(base, base + count, sizeof(float) * static_cast<size_t>(remaining));
                std::fill(base + remaining, base + m_spec.segment, 0.0f);
            }
        }
        std::memmove(m_impl->weightSum.data(), m_impl->weightSum.data() + count,
                     sizeof(double) * static_cast<size_t>(remaining));
        std::fill(m_impl->weightSum.begin() + remaining, m_impl->weightSum.end(), 0.0);

        windowStart += count;
        return true;
    };

    auto discardStems = [&] {
        for (auto &writer : writers)
            writer->close();
        for (int stem = 0; stem < m_spec.stems; ++stem) {
            const QString path = outputDir + QLatin1Char('/') + baseName + QLatin1Char('_')
                + names.at(stem) + QStringLiteral(".wav");
            QFile::remove(path);
        }
    };

    for (int index = 0; index < static_cast<int>(starts.size()); ++index) {
        if (cancel && cancel->load()) {
            discardStems();
            if (error)
                *error = QStringLiteral("cancelled");
            return false;
        }

        const int start = starts[index];

        // Normalise this segment, zero-padding past the end of the track.
        std::fill(chunk.begin(), chunk.end(), 0.0f);
        const int available = std::min(m_spec.segment, static_cast<int>(frames) - start);
        for (int i = 0; i < available; ++i) {
            for (int c = 0; c < m_spec.channels; ++c) {
                const double value = interleaved[(static_cast<qint64>(start) + i) * m_spec.channels + c];
                // The graph is [batch, channels, time]: channel-major, not
                // interleaved like the WAV it came from.
                chunk[static_cast<size_t>(c) * m_spec.segment + i] =
                    static_cast<float>((value - mean[c]) / deviation[c]);
            }
        }

        // Crossfade ramps: only on sides that actually meet another segment.
        std::fill(m_impl->weight.begin(), m_impl->weight.end(), 1.0f);
        if (index > 0) {
            for (int i = 0; i < m_spec.overlap; ++i)
                m_impl->weight[i] = static_cast<float>(i) / static_cast<float>(m_spec.overlap);
        }
        if (index < static_cast<int>(starts.size()) - 1) {
            for (int i = 0; i < m_spec.overlap; ++i) {
                m_impl->weight[m_spec.segment - 1 - i] =
                    static_cast<float>(i) / static_cast<float>(m_spec.overlap);
            }
        }

        if (qEnvironmentVariableIsSet("STEMHAND_DUMP_CHUNK") && index == 0) {
            QFile dump(qEnvironmentVariable("STEMHAND_DUMP_CHUNK"));
            if (dump.open(QIODevice::WriteOnly))
                dump.write(reinterpret_cast<const char *>(chunk.data()),
                           static_cast<qint64>(chunk.size() * sizeof(float)));
        }

        std::vector<Ort::Value> inputs;
        inputs.push_back(Ort::Value::CreateTensor<float>(
            memory, chunk.data(), chunk.size(), inputShape.data(), inputShape.size()));

        const QByteArray inputNameBytes = m_spec.inputName.toUtf8();
        const QByteArray outputNameBytes = m_spec.outputName.toUtf8();
        const char *inputName = inputNameBytes.constData();
        const char *outputName = outputNameBytes.constData();
        std::vector<Ort::Value> outputs;
        try {
            outputs = m_impl->session->Run(Ort::RunOptions{nullptr}, &inputName, inputs.data(), 1,
                                           &outputName, 1);
        } catch (const Ort::Exception &exception) {
            if (error)
                *error = QStringLiteral("ONNX Runtime: %1")
                             .arg(QString::fromUtf8(exception.what()));
            return false;
        }

        const float *output = outputs[0].GetTensorData<float>();
        const int offset = start - windowStart;
        const int count = std::min(m_spec.segment, static_cast<int>(frames) - start);

        for (int stem = 0; stem < m_spec.stems; ++stem) {
            for (int c = 0; c < m_spec.channels; ++c) {
                const float *source =
                    output + (static_cast<size_t>(stem) * m_spec.channels + c) * m_spec.segment;
                float *target =
                    m_impl->accum.data() + (static_cast<size_t>(stem) * m_spec.channels + c) * m_spec.segment;
                for (int i = 0; i < count; ++i) {
                    const int position = offset + i;
                    if (position >= m_spec.segment)
                        break;
                    target[position] += source[i] * m_impl->weight[i];
                }
            }
        }
        for (int i = 0; i < count; ++i) {
            const int position = offset + i;
            if (position >= m_spec.segment)
                break;
            m_impl->weightSum[position] += m_impl->weight[i];
        }

        if (!flushUntil(start + hop))
            return false;

        if (progress)
            progress(index + 1, static_cast<int>(starts.size()));
    }

    if (!flushUntil(static_cast<int>(frames)))
        return false;

    for (auto &writer : writers)
        writer->close();
    return true;
#else
    Q_UNUSED(interleaved)
    Q_UNUSED(outputDir)
    Q_UNUSED(baseName)
    Q_UNUSED(progress)
    if (error)
        *error = QStringLiteral("this build has no ONNX Runtime support");
    return false;
#endif
}

} // namespace stemhand
