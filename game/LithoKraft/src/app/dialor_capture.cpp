// dialor_capture: headless screenshots of the Dialor in the Component Test
// scene (manual tool, not a ctest entry; run: ./dialor_capture <outdir>).
//
// Built for the 2026-12-18 Dialor 8-stills wiring verification. It builds the
// REAL componenttest dimension and the REAL cComponentTestWorld layout (the
// same calls game.cpp makes for --component-test), finds the Dialor pad, then
// steps the pad Dialor's cell state across the eight needle-still bands
// (dialorTopLook in appearance.cpp), remeshing with the production mesher +
// block appearance and rendering close views with the software renderer:
//   dialor_v000.png / v009 / v017 / v025 / v032 / v040 / v041 / v049 /
//   v057 / v064.png  (one per band representative, incl. 0, 32 and 64)
//   dialor_pad.png   (wide shot of the whole pad at 64)
// The model-registry report and the band table are printed to stdout.
#include <algorithm>
#include <cmath>
#include <cstdio>
#include <cstdlib>
#include <filesystem>
#include <string>
#include <tuple>
#include <vector>

#include "litholattice/core/math.h"
#include "litholattice/mcp/mcp_senses.h"  // encodePngRgb
#include "litholattice/render/block_materials.h"
#include "litholattice/render/mesher.h"
#include "litholattice/render/software_renderer.h"
#include "litholattice/world/chunk_map.h"
#include "litholattice/world/dimension.h"
#include "litholattice/world/mesh_input.h"
#include "lithokraft/content/appearance.h"        // dialorTopLook, blockAppearance
#include "lithokraft/content/blocks.h"            // blockRegistry
#include "lithokraft/content/component_models.h"  // cComponentModels
#include "lithokraft/content/component_test_world.h"
#include "lithokraft/game/dimensions.h"  // createDimensions
#include "lithokraft/game/resource_manager.h"

namespace fs = std::filesystem;
using litholattice::Vec3;

namespace {

fs::path g_exeDir;
std::string sourceRoot() {
  auto ok = [](const fs::path& r) { std::error_code ec; return fs::exists(r / "game" / "LithoKraft" / "assets" / "worldgen" / "wafer.json", ec); };
  if (const char* env = std::getenv("LITHO_SOURCE_ROOT")) if (ok(env)) return env;
  std::error_code ec;
  for (fs::path start : {g_exeDir, fs::current_path(ec)}) {
    for (fs::path p = start; !p.empty(); p = p.parent_path()) {
      if (ok(p)) return p.string();
      if (p == p.parent_path()) break;
    }
  }
  return ".";
}
std::string readFile(const std::string& path) {
  FILE* f = std::fopen(path.c_str(), "rb");
  if (!f) return "";
  std::fseek(f, 0, SEEK_END);
  const long n = std::ftell(f);
  std::fseek(f, 0, SEEK_SET);
  std::string s(size_t(std::max(0L, n)), '\0');
  s.resize(std::fread(s.data(), 1, s.size(), f));
  std::fclose(f);
  return s;
}
bool writeFile(const std::string& path, const std::vector<uint8_t>& d) {
  FILE* f = std::fopen(path.c_str(), "wb");
  if (!f) return false;
  const size_t n = std::fwrite(d.data(), 1, d.size(), f);
  std::fclose(f);
  return n == d.size();
}

bool renderView(const std::vector<litholattice::PackedVertex>& verts, float ox, float oy, float oz,
                const std::vector<uint32_t>& tex, uint32_t layers, Vec3 eye, Vec3 target, float fovDeg,
                int imgW, int imgH, const std::string& path) {
  litholattice::cSoftwareRenderer sw;
  sw.setPerPixelShading(true);
  sw.setTextures(tex.data(), layers);
  sw.resize(uint32_t(imgW), uint32_t(imgH));
  sw.clear(0xFF94B3DB);
  Vec3 fwd{target.x - eye.x, target.y - eye.y, target.z - eye.z};
  const float len = std::sqrt(fwd.x * fwd.x + fwd.y * fwd.y + fwd.z * fwd.z);
  fwd.x /= len; fwd.y /= len; fwd.z /= len;
  const litholattice::Mat4 vp = litholattice::mul(
      litholattice::perspective(float(double(fovDeg) * 3.14159265358979 / 180.0), float(imgW) / float(imgH), 0.1f, 2000.f),
      litholattice::lookDir(eye, fwd));
  litholattice::Mat4 t = litholattice::Mat4::identity();
  t.m[12] = ox; t.m[13] = oy; t.m[14] = oz;
  const litholattice::Mat4 mvp = litholattice::mul(vp, t);
  sw.renderMesh(verts.data(), verts.size(), mvp.m);
  const auto& fb = sw.framebuffer();
  std::vector<uint8_t> rgb(size_t(imgW) * imgH * 3);
  for (size_t i = 0, n = rgb.size() / 3; i < n; ++i) {
    const uint32_t p = fb.pixels[i];
    rgb[3 * i] = uint8_t(p >> 16); rgb[3 * i + 1] = uint8_t(p >> 8); rgb[3 * i + 2] = uint8_t(p);
  }
  std::vector<uint8_t> png;
  if (!litholattice::mcp::encodePngRgb(imgW, imgH, rgb.data(), png) || !writeFile(path, png)) return false;
  std::printf("[OK] %s (%zu bytes)\n", path.c_str(), png.size());
  return true;
}

}  // namespace

int main(int argc, char** argv) {
  if (argc > 0 && argv[0]) g_exeDir = fs::absolute(argv[0]).parent_path();
  const std::string outDir = argc > 1 ? argv[1] : "./dialor-shots";
  fs::create_directories(outDir);
  const std::string root = sourceRoot();

  litholattice::WorldgenSettings settings;
  settings.seed = 0;
  const std::string ctJson = readFile(root + "/game/LithoKraft/assets/worldgen/componenttest.json");
  if (!ctJson.empty()) settings.generators["componenttest"] = ctJson;
  litholattice::cDimensionReg reg = lithokraft::createDimensions(settings);
  litholattice::Dimension* dim = reg.find("componenttest");
  if (!dim || !dim->generator) { std::fprintf(stderr, "dialor_capture: no componenttest generator\n"); return 1; }
  const auto& gen = *dim->generator;
  const litholattice::cBlockReg& blocks = lithokraft::blockRegistry();

  litholattice::ChunkMap map;
  map.setRegistry(&blocks);
  int gx0 = 0, gz0 = 0, gx1 = 0, gz1 = 0;
  lithokraft::cComponentTestWorld::gridChunks(gx0, gz0, gx1, gz1);
  for (int cx = gx0; cx < gx1; ++cx)
    for (int cz = gz0; cz < gz1; ++cz)
      if (auto col = gen.generate(cx, cz)) map.insert(std::move(col));
  float sx = 0, sz = 0, syaw = 0;
  lithokraft::cComponentTestWorld::spawn(sx, sz, syaw);
  const int floorY = map.surfaceY(int(sx), int(sz));
  const lithokraft::cComponentTestWorld::Layout L = lithokraft::cComponentTestWorld().build(map, floorY);
  const lithokraft::cComponentTestWorld::Pad* pad = nullptr;
  for (const auto& p : L.pads) if (p.id == "dialor") pad = &p;
  if (!pad) { std::fprintf(stderr, "dialor_capture: no dialor pad in the layout\n"); return 1; }
  std::printf("dialor_capture: %zu pads, %d components, floor y=%d; dialor pad centre (%d, %d, %d)\n",
              L.pads.size(), L.components, floorY, pad->cx, floorY + 1, pad->cz);

  // Model registry verdict (this is where the delivered .lthm files are judged).
  const auto& models = lithokraft::cComponentModels::instance();
  std::printf("dialor_capture: component model report: \"%s\"\n", models.report().c_str());
  int failures = 0;
  bool allFound = true;
  for (const char* n : {"dialor_v01", "dialor_v32", "dialor_v64", "dialor_v016", "dialor_v048", "dialor_v080",
                        "dialor_v112", "dialor_v144", "dialor_v176", "dialor_v208", "dialor_v240"}) {
    const bool found = models.find(n) != nullptr;
    allFound = allFound && found;
    std::printf("  model %-14s %s\n", n, found ? "loaded" : "MISSING");
  }

  // Band table, straight from dialorTopLook.
  std::printf("dialor_capture: band table:");
  const char* prev = "";
  for (int v = 0; v <= 64; ++v) {
    const auto dl = lithokraft::dialorTopLook(litholattice::makeState(v, 0, 0, v > 0));
    if (dl.still != prev) { std::printf(" %d->%s", v, dl.still); prev = dl.still; }
  }
  std::printf("\n");

  // The same Dialor assertions the signal selftest makes (band table for every
  // dial value x on/off, readout footprint, readout window on every still's
  // model top), so this tool gives the wiring verdict without the full suite.
  {
    bool look = true;
    for (int v = 0; v <= 64; ++v)
      for (bool on : {true, false}) {
        const auto dl = lithokraft::dialorTopLook(litholattice::makeState(v, v & 3, 0, on));
        const std::string want = v <= 8    ? "v016"
                                 : v <= 16 ? "v048"
                                 : v <= 24 ? "v080"
                                 : v <= 32 ? "v112"
                                 : v <= 40 ? "v144"
                                 : v <= 48 ? "v176"
                                 : v <= 56 ? "v208"
                                           : "v240";
        look = look && dl.value == v && want == dl.still && dl.readoutX == 60 && dl.readoutY == 52;
      }
    std::printf("dialor_capture: band-table assertion (all 65 values x on/off, readout origin 60,52): %s\n",
                look ? "PASS" : "FAIL");
    if (!look) ++failures;
    int x0 = 0, x1 = 0, z0 = 0, z1 = 0;
    lithokraft::v2ReadoutFootprint(60, 52, x0, x1, z0, z1, lithokraft::kReadout3W, lithokraft::kReadout3H);
    const bool covers = x0 * 8 <= 60 && x1 * 8 >= 104 && z0 * 8 <= 52 && z1 * 8 >= 80;
    std::printf("dialor_capture: readout footprint covers the three-digit box: %s\n", covers ? "PASS" : "FAIL");
    if (!covers) ++failures;
    bool onTop = true;
    for (const char* m : {"dialor_v01", "dialor_v32", "dialor_v64", "dialor_v016", "dialor_v048", "dialor_v080",
                          "dialor_v112", "dialor_v144", "dialor_v176", "dialor_v208", "dialor_v240"}) {
      const lithokraft::foliage::Mesh* mesh = models.find(m);
      const int t = mesh ? lithokraft::cComponentModels::topAt(*mesh, (x0 + x1) / 2, (z0 + z1) / 2) : -1;
      std::printf("  readout-window topAt %-14s %d\n", m, t);
      onTop = onTop && t >= 0 && t < 16;
    }
    std::printf("dialor_capture: readout window sits on the model top (all 11 stills): %s\n", onTop ? "PASS" : "FAIL");
    if (!onTop) ++failures;
  }

  // Resources (pack_128, the full-fidelity pack), exactly like the game loads them.
  const std::string engineAssets = root + "/engine/assets", gameAssets = root + "/game/LithoKraft/assets";
  lithokraft::cResourceMgr rm({engineAssets, gameAssets, fs::path(gameAssets) / "packs" / "pack_128"});
  rm.reload();
  const auto materialsPtr = rm.materials();
  litholattice::MeshContext mctx{blocks, *materialsPtr, &lithokraft::blockAppearance()};
  const litholattice::cTextureReg& texReg = rm.textures();
  const uint32_t layers = uint32_t(texReg.textures().size());
  std::vector<uint32_t> tex(size_t(layers) * 256, 0xFFFF00FFu);
  for (uint32_t layer = 0; layer < layers; ++layer) {
    const litholattice::Image& img = texReg.texture(litholattice::TextureId{uint16_t(layer)}).image;
    if (img.empty() || img.width() <= 0 || img.height() <= 0) continue;
    for (int y = 0; y < 16; ++y) {
      const int y0 = y * img.height() / 16, y1 = std::max(y0 + 1, (y + 1) * img.height() / 16);
      for (int x = 0; x < 16; ++x) {
        const int x0 = x * img.width() / 16, x1 = std::max(x0 + 1, (x + 1) * img.width() / 16);
        uint32_t sum[4] = {0, 0, 0, 0};
        int n = 0;
        for (int sy = y0; sy < y1; ++sy)
          for (int sx = x0; sx < x1; ++sx, ++n) { const uint8_t* p = img.pixel(sx, sy); for (int k = 0; k < 4; ++k) sum[k] += p[k]; }
        tex[size_t(layer) * 256 + size_t(y) * 16 + size_t(x)] =
            (uint32_t(n ? sum[3] / uint32_t(n) : 0xFF) << 24) | (uint32_t(n ? sum[0] / uint32_t(n) : 0) << 16) |
            (uint32_t(n ? sum[1] / uint32_t(n) : 0) << 8) | uint32_t(n ? sum[2] / uint32_t(n) : 0);
      }
    }
  }
  std::printf("dialor_capture: %u texture layers (%s)\n", layers, rm.stackDescription().c_str());

  // Mesh the 3x3 sub-chunks around the pad (the pad is 48x48; we render the centre chunk column).
  const int cellY = floorY + 1;
  auto meshPad = [&]() {
    std::vector<litholattice::PackedVertex> verts;
    float ox = 0, oy = 0, oz = 0;
    bool first = true;
    for (int dx = -1; dx <= 1; ++dx)
      for (int dz = -1; dz <= 1; ++dz) {
        const int cx = (pad->cx >> 4) + dx, cz = (pad->cz >> 4) + dz, sy = cellY >> 4;
        auto in = litholattice::snapshotForMeshing(map, blocks, cx, sy, cz, 0, 0);
        if (!in) continue;
        litholattice::ChunkMesh m = litholattice::meshSubChunk(*in, mctx);
        if (m.verts.empty()) continue;
        if (first) { ox = float(cx * 16); oy = float(sy * 16); oz = float(cz * 16); first = false; }
        // Rebase every sub-chunk into the first sub-chunk's frame. NOTE:
        // PackedVertex positions are uint16 in 1/16 block units local to the
        // sub-chunk, so a one-chunk offset is 256, not 16.
        const int bx = (cx * 16 - int(ox)) * 16, by = (sy * 16 - int(oy)) * 16, bz = (cz * 16 - int(oz)) * 16;
        for (auto v : m.verts) {
          v.x = uint16_t(int(v.x) + bx); v.y = uint16_t(int(v.y) + by); v.z = uint16_t(int(v.z) + bz);
          verts.push_back(v);
        }
      }
    return std::tuple<std::vector<litholattice::PackedVertex>, float, float, float>{verts, ox, oy, oz};
  };

  if (!allFound) ++failures;
  const float ccx = pad->cx + 0.5f, ccz = pad->cz + 0.5f, topY = float(cellY + 1);
  for (int v : {0, 9, 17, 25, 32, 40, 41, 49, 57, 64}) {
    map.setState(pad->cx, cellY, pad->cz, litholattice::makeState(v, 0, 0, v > 0));
    const auto [verts, ox, oy, oz] = meshPad();
    std::printf("dialor_capture: v=%d verts=%zu origin=(%.0f, %.0f, %.0f) cell=(%d, %d, %d) state=%u\n", v,
                verts.size(), ox, oy, oz, pad->cx, cellY, pad->cz, unsigned(map.getState(pad->cx, cellY, pad->cz)));
    if (v == 0) {
      float mnx = 1e9, mxx = -1e9, mny = 1e9, mxy = -1e9, mnz = 1e9, mxz = -1e9;
      for (const auto& pv : verts) {
        const float wx = pv.x / 16.f + ox, wy = pv.y / 16.f + oy, wz = pv.z / 16.f + oz;
        mnx = std::min(mnx, wx); mxx = std::max(mxx, wx); mny = std::min(mny, wy); mxy = std::max(mxy, wy);
        mnz = std::min(mnz, wz); mxz = std::max(mxz, wz);
      }
      std::printf("dialor_capture: world vert bounds x[%.1f, %.1f] y[%.1f, %.1f] z[%.1f, %.1f]; pad spawn=(%.1f, %.1f)\n",
                  mnx, mxx, mny, mxy, mnz, mxz, pad->spawnX, pad->spawnZ);
    }
    char name[64];
    std::snprintf(name, sizeof name, "/dialor_v%03d.png", v);
    // Oblique close view from the aisle side (front faces -Z), needle + readout in frame.
    // (Eye/target are world-space: renderView's model matrix carries the chunk offset.)
    const Vec3 eye{ccx + 1.7f, topY + 2.1f, ccz - 2.9f};
    const Vec3 tgt{ccx, topY - 0.15f, ccz};
    if (!renderView(verts, ox, oy, oz, tex, layers, eye, tgt, 50.f, 900, 900, outDir + name)) ++failures;
  }
  // Wide pad shot at 64.
  map.setState(pad->cx, cellY, pad->cz, litholattice::makeState(64, 0, 0, true));
  {
    const auto [verts, ox, oy, oz] = meshPad();
    const Vec3 eye{pad->spawnX, topY + 6.5f, pad->spawnZ - 6.0f};
    const Vec3 tgt{ccx, topY - 0.6f, ccz};
    if (!renderView(verts, ox, oy, oz, tex, layers, eye, tgt, 60.f, 1280, 720, outDir + "/dialor_pad.png")) ++failures;
  }
  std::printf("dialor_capture: done, %d failures\n", failures);
  return failures ? 1 : 0;
}
