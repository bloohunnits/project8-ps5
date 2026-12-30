// Project 8 on the layer alone: the converted game, the layer's own graphics driver, sound and controller,
// and none of the port's replacement renderer. The first PS5 step, and the reference to compare with later.


#include <atomic>
#include <string>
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

extern std::atomic<bool> rex_ps5_texture_pack_on, rex_ps5_skater_pack_on;
void p8_apply_delay(unsigned mode);
namespace {
class PlainApp : public rex::app::TitleApp {
 public:
  PlainApp() : TitleApp("thps_p8", kPPCImageConfig) {}

 protected:
  rex::Result<void> OnConfigure(rex::SettingsRegistry& settings) override {
    for (const auto& [name, value] : {std::pair{"gpu.driver", "vulkan"}, {"ui.driver", "sdl3"}, {"apu.driver", "sdl3"}, {"hid.drivers", "sdl3"},
                                      // New shaders are built beside the game, as on a PC: what needs one appears some frames later. Waiting for
                                      // them froze the picture for up to 2 s the first time in a place. The frames stay, without that piece.
                                      {"gpu.xenos.async_shader_compilation", "true"}, {"gpu.vulkan.async_skip_incomplete_frames", "false"},
                                      // As the public PS5 ports: submit once a frame.
                                      {"gpu.vulkan.submit_on_primary_buffer_end", "false"},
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
    if (auto set = settings.SetText(rex::SettingLayer::kTitle, "gpu.xenos.picture_filter", std::to_string(hud::SavedFilter())); !set) REXLOG_WARN("filter: {}", set.error().GetDescription());
    for (const auto& [name, value] : {std::pair{"gpu.xenos.contact_shading", hud::SavedContact() ? "80" : "0"}, {"gpu.xenos.soft_shadows", hud::SavedSoftShadows() ? "true" : "false"}})
      if (auto set = settings.SetText(rex::SettingLayer::kTitle, name, value); !set) REXLOG_WARN("{}: {}", name, set.error().GetDescription());
    if (hud::SavedRaysAtStart())
      for (const auto& [name, value] : {std::pair{"gpu.vulkan.ray_tracing", "true"}, {"gpu.xenos.bounce_level", hud::kRaysLevel}, {"gpu.xenos.bounce_light", "250"}})
        if (auto set = settings.SetText(rex::SettingLayer::kTitle, name, value); !set) REXLOG_WARN("{}: {}", name, set.error().GetDescription());
    rex_ps5_texture_pack_on = hud::SavedMenus();
    rex_ps5_skater_pack_on = hud::SavedSkater();
    hud::ApplyBoard(hud::SavedBoard());
    if (hud::SavedScale() == 1)
      for (const char* name : {"gpu.resolution_scale_x", "gpu.resolution_scale_y"})
        if (auto set = settings.SetText(rex::SettingLayer::kTitle, name, "1"); !set) REXLOG_WARN("{}: {}", name, set.error().GetDescription());
    return rex::Ok();
  }
  rex::Result<void> OnInit() override {
    dump_gate::Enforce(GetTitleRuntime().GetTitlePaths().game_root.Get());
    if (hud::SavedDelay()) p8_apply_delay(15);
    hud::Add(GetUI(), GetGraphics().GetSettings().resolution_scale_x.Get());
    return rex::Ok();
  }
};
}  // namespace
REX_TITLE_APP(PlainApp)
