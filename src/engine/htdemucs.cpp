#include "htdemucs.h"

#include "waveformseparator.h"

namespace stemhand {
namespace {

SeparatorSpec htdemucsSpec()
{
    SeparatorSpec spec;
    spec.sampleRate = HtdemucsSeparator::kSampleRate;
    spec.segment = HtdemucsSeparator::kSegment;
    spec.overlap = HtdemucsSeparator::kOverlap;
    spec.stems = HtdemucsSeparator::kStems;
    spec.channels = HtdemucsSeparator::kChannels;
    spec.stemNames = HtdemucsSeparator::stemNames();
    spec.inputName = QStringLiteral("input");
    spec.outputName = QStringLiteral("output");
    return spec;
}

} // namespace

QStringList HtdemucsSeparator::stemNames()
{
    return {QStringLiteral("drums"), QStringLiteral("bass"), QStringLiteral("other"),
            QStringLiteral("vocals")};
}

struct HtdemucsSeparator::Impl
{
    WaveformSeparator separator{htdemucsSpec()};
};

HtdemucsSeparator::HtdemucsSeparator()
    : m_impl(std::make_unique<Impl>())
{
}

HtdemucsSeparator::~HtdemucsSeparator() = default;

bool HtdemucsSeparator::load(const QString &modelPath, int threads, QString *error)
{
    return m_impl->separator.load(modelPath, threads, error);
}

bool HtdemucsSeparator::separate(const QVector<float> &interleaved, const QString &outputDir,
                                 const QString &baseName, QString *error,
                                 const std::function<void(int, int)> &progress,
                                 const std::atomic_bool *cancel)
{
    return m_impl->separator.separate(interleaved, outputDir, baseName, error, progress, cancel);
}

} // namespace stemhand
