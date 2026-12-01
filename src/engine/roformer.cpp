#include "roformer.h"

#include "waveformseparator.h"

namespace stemhand {
namespace {

SeparatorSpec roformerSpec()
{
    SeparatorSpec spec;
    spec.sampleRate = RoformerSeparator::kSampleRate;
    spec.segment = RoformerSeparator::kSegment;
    spec.overlap = RoformerSeparator::kOverlap;
    spec.stems = RoformerSeparator::kStems;
    spec.channels = RoformerSeparator::kChannels;
    spec.stemNames = RoformerSeparator::stemNames();
    spec.inputName = QStringLiteral("mix");
    spec.outputName = QStringLiteral("sources");
    return spec;
}

} // namespace

QStringList RoformerSeparator::stemNames()
{
    return {QStringLiteral("vocals"), QStringLiteral("other")};
}

struct RoformerSeparator::Impl
{
    WaveformSeparator separator{roformerSpec()};
};

RoformerSeparator::RoformerSeparator()
    : m_impl(std::make_unique<Impl>())
{
}

RoformerSeparator::~RoformerSeparator() = default;

bool RoformerSeparator::load(const QString &modelPath, int threads, QString *error)
{
    return m_impl->separator.load(modelPath, threads, error);
}

bool RoformerSeparator::separate(const QVector<float> &interleaved, const QString &outputDir,
                                 const QString &baseName, QString *error,
                                 const std::function<void(int, int)> &progress,
                                 const std::atomic_bool *cancel)
{
    return m_impl->separator.separate(interleaved, outputDir, baseName, error, progress, cancel);
}

} // namespace stemhand
