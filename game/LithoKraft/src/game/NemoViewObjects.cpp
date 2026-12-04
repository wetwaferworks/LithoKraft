// Nemo View object table (see NemoViewObjects.h).
#include "lithokraft/game/NemoViewObjects.h"

#include <utility>

#include "litholattice/render/nemo_view.h"
#include "lithokraft/content/blocks.h"
#include "litholattice/assets/texture_registry.h"

namespace lithokraft {

std::shared_ptr<const std::vector<uint8_t>> buildNemoObjectTable(const litholattice::BlockMaterials& mats) {
  using litholattice::nemoview::ObjectId;
  const std::pair<litholattice::BlockId, ObjectId> rules[] = {
      {kStone, ObjectId::Wall},          {kStoneSlab, ObjectId::Wall},
      {kFrostedGlass, ObjectId::Door},   {kGlass, ObjectId::Translucent},
      {kLamp, ObjectId::Light},          {kMazeKey, ObjectId::Key},
      {kMazeExit, ObjectId::Exit},       {kRedTorch, ObjectId::Light},
      {kBlueTorch, ObjectId::Light},     {kColorLamp16, ObjectId::Light},
      {kColorLamp32, ObjectId::Light},   {kColorLamp64, ObjectId::Light},
      {kColorLamp128, ObjectId::Light},  {kColorLamp256, ObjectId::Light},  // 2026-12-04 RGB128 / RGB256
      {kAluminumBlock, ObjectId::Floor}, {kCopperBlock, ObjectId::Floor},
      {kGrass, ObjectId::Floor},         {kDirt, ObjectId::Floor},
      {kWaferSilicon, ObjectId::Floor},  {kSiliconSlab, ObjectId::Floor},
      {kDirtSlab, ObjectId::Floor},
  };
  std::vector<uint8_t> table;
  std::vector<uint8_t> set;
  for (const auto& [block, object] : rules) {
    for (size_t f = 0; f < litholattice::kFaceSlotCount; ++f)
      for (bool active : {false, true}) {
        const uint32_t layer = mats.face(block, litholattice::FaceSlot(f), active).layer;
        if (layer >= table.size()) {
          table.resize(layer + 1, uint8_t(ObjectId::Other));
          set.resize(layer + 1, 0);
        }
        if (!set[layer]) {
          table[layer] = uint8_t(object);
          set[layer] = 1;
        }
      }
  }
  if (table.size() < 4096) table.resize(4096, uint8_t(ObjectId::Other));  // layers past the rules read as Other
  return std::make_shared<const std::vector<uint8_t>>(std::move(table));
}

std::shared_ptr<const std::vector<uint32_t>> buildNemoTextureColors(const litholattice::cTextureReg& textures) {
  const auto src = textures.textures();
  const int tile = textures.tileSize();
  std::vector<uint32_t> table(src.size(), 0);
  for (size_t i = 0; i < src.size(); ++i) {
    const litholattice::Image& img = src[i].image;
    if (img.width() != tile || img.height() != tile || img.pixels().size() < size_t(tile) * size_t(tile) * 4)
      continue;
    table[i] = litholattice::nemoview::sampleTextureColorRgba(img.pixels().data(), tile);
  }
  return std::make_shared<const std::vector<uint32_t>>(std::move(table));
}

}  // namespace lithokraft
