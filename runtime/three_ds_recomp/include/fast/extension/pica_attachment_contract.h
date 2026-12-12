#pragma once

#include "fast/renderer3ds/pica_attachment_contract.h"

#include <array>

namespace Fast::Extension {

using Renderer3ds::PicaAttachmentFeatureRequests;
using Renderer3ds::PicaAttachmentIndex;
using Renderer3ds::PicaAttachmentRequirements;
using Renderer3ds::PicaAuxiliaryOutput;
using Renderer3ds::PicaAuxiliaryOutputFor;
using Renderer3ds::PicaColorAttachment;
using Renderer3ds::kAllPicaAuxiliaryOutputs;
using Renderer3ds::kExtendedPicaAuxiliaryOutputs;
using Renderer3ds::kPicaBaseInstrumentedColorAttachmentCount;
using Renderer3ds::kPicaColorAttachmentCount;
using Renderer3ds::operator|;
using Renderer3ds::operator|=;

// Keep the load-op and in-pass versions of a PICA memory fill bit-identical.
[[nodiscard]] inline std::array<float, 4> PicaMemoryFillColor(
    PicaColorAttachment attachment, const std::array<float, 4>& sceneColor) {
    switch (attachment) {
        case PicaColorAttachment::SceneColor: return sceneColor;
        case PicaColorAttachment::NormalGuide: return {0.5F, 0.5F, 1.0F, 0.0F};
        case PicaColorAttachment::AmbientGuide: return {1.0F, 1.0F, 1.0F, 0.0F};
        case PicaColorAttachment::FogGuide:
        case PicaColorAttachment::OutlineGeometryGuide: return {0.0F, 0.0F, 0.0F, 1.0F};
        default: return {};
    }
}

} // namespace Fast::Extension
