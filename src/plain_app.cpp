// Project 8 on the layer alone: the converted game, the layer's own graphics driver, sound and controller,
// and none of the port's replacement renderer. The first PS5 step, and the reference to compare with later.


#include <rex/kernel/title_runtime.h>
#include <rex/kernel/title_paths.h>
#include <rex/app/title_app.h>
#include <rex/logging/logger.h>
#include <rex/settings_registry.h>

#include <rex/gpu/graphics_system.h>
#include <rex/ui/ui_system.h>

#include "dump_gate.h"
#include "hud.h"

#include "thps_p8_init.h"

namespace {
class PlainApp : public rex::app::TitleApp {
 public:
  PlainApp() : TitleApp("thps_p8", kPPCImageConfig) {}

 protected:
  rex::Result<void> OnConfigure(rex::SettingsRegistry& settings) override {
    for (const auto& [name, value] : {std::pair{"gpu.driver", "vulkan"}, {"ui.driver", "sdl3"}, {"apu.driver", "sdl3"}, {"hid.drivers", "sdl3"},
                                      // As the public PS5 ports: wait for a new shader rather than drop frames, and submit once a frame.
                                      {"gpu.xenos.async_shader_compilation", "false"}, {"gpu.vulkan.submit_on_primary_buffer_end", "false"},
                                      // Twice the 360's 1040x584 each way, as GoldenEye's port does.
                                      {"gpu.resolution_scale_x", "2"}, {"gpu.resolution_scale_y", "2"},
                                      // 16x: sharper ground far away; no cost measured on the PS5.
                                      {"gpu.anisotropic_override", "5"},
                                      // The speed switches the Project 8 port's launcher turns on (gui/src/settings.cpp there has the reasons).
                                      {"gpu.xenos.cp_fastpath", "true"},
                                      {"gpu.xenos.primitive_processor_cache_min_indices", "4096"},
                                      {"gpu.xenos.native_residency", "true"},
                                      {"gpu.xenos.native_prefetch", "true"},
                                      {"gpu.xenos.native_prefetch_reuse", "true"},
                                      {"gpu.xenos.native_prefetch_hash_async", "true"},
                                      {"gpu.xenos.texture_key_compact_hash", "true"},
                                      {"gpu.vulkan.sampler_set_reuse", "true"},
                                      {"gpu.vulkan.texture_request_reuse", "true"},
                                      {"gpu.vulkan.texture_last_view_cache", "true"},
                                      {"gpu.vulkan.texture_descriptor_set_adjacent_reuse", "true"},
                                      {"gpu.vulkan.texture_descriptor_set_adjacent_identity_fastpath", "true"},
                                      {"gpu.vulkan.texture_descriptor_set_adjacent_bound_state_reuse", "true"},
                                      {"gpu.xenos.texture_flat_index", "true"},
                                      {"gpu.vulkan.presenter_paint_pipeline_cache_fix", "true"},
                                      {"gpu.xenos.native_hash_min_bytes", "99999999"},
                                      {"gpu.xenos.native_prefetch_hash_early", "true"},
                                      {"gpu.xenos.native_range_head_prefetch", "true"},
                                      {"gpu.vulkan.constants_dynamic_offsets", "true"},
                                      {"perf.defer_cp_counters", "false"},  // Deferred counts are lost on the second graphics thread
                                      {"gpu.xenos.native_index", "true"}, {"gpu.xenos.native_vertex", "true"},
                                      // Read the game's commands on one thread and draw on another; the order the game sees is unchanged.
                                      {"gpu.xenos.cp_pipeline", "true"},
                                      // As Midnight Club's PS5 port: the default copies GPU-written memory again every frame.
                                      {"gpu.xenos.clear_memory_page_state", "false"},
                                      // The GPU time on the on-screen display.
                                      // Textures that share a 16 KB page with data the game rewrites every frame would be loaded again every frame.
                                      {"gpu.xenos.texture_compare", "true"},
                                      {"gpu.vulkan.timestamp_queries", "true"}})
      if (auto set = settings.SetText(rex::SettingLayer::kTitle, name, value); !set) REXLOG_WARN("{}: {}", name, set.error().GetDescription());
    return rex::Ok();
  }
  rex::Result<void> OnInit() override {
    dump_gate::Enforce(GetTitleRuntime().GetTitlePaths().game_root.Get());
    hud::Add(GetUI(), GetGraphics().GetSettings().resolution_scale_x.Get());
    return rex::Ok();
  }
};
}  // namespace
REX_TITLE_APP(PlainApp)
