@echo off

set bh=%~dp0bin2hex.exe
set cl=%VULKAN_SDK%\Bin\glslangValidator.exe
set tmpf=%~dp0spirv\data.spv
set outf=+spirv\shader_data.c

echo %bin2hex%

mkdir %~dp0spirv

del /Q %~dp0spirv\shader_data.c
del /Q "%tmpf%"

@rem compile individual shaders

for %%f in (*.vert) do (
    "%cl%" -S vert -V -o "%tmpf%" "%%f"
    "%bh%" "%tmpf%" %outf% %%~nf_vert_spv
    del /Q "%tmpf%"
)

for %%f in (*.frag) do (
    "%cl%" -S frag -V -o "%tmpf%" "%%f"
    "%bh%" "%tmpf%" %outf% %%~nf_frag_spv
    del /Q "%tmpf%"
)

"%cl%" -S frag -V -o "%tmpf%" ssr_material_receiver.frag -DUSE_PARALLAX
"%bh%" "%tmpf%" %outf% ssr_material_receiver_parallax_frag_spv
del /Q "%tmpf%"

"%cl%" -S frag -V -o "%tmpf%" ssr_material_receiver.frag -DUSE_NORMAL
"%bh%" "%tmpf%" %outf% ssr_material_receiver_normal_frag_spv
del /Q "%tmpf%"

for %%f in (GATHER COMPOSITE) do (
    "%cl%" -S frag -V -DOVA_HALF_DOF_%%f -o "%tmpf%" scene_effects.frag
    if "%%f"=="GATHER" "%bh%" "%tmpf%" %outf% scene_effects_half_dof_gather_frag_spv
    if "%%f"=="COMPOSITE" "%bh%" "%tmpf%" %outf% scene_effects_half_dof_composite_frag_spv
    del /Q "%tmpf%"
)

"%cl%" -S frag -V -DOVA_WET_REFLECTIONS -o "%tmpf%" scene_effects.frag
"%bh%" "%tmpf%" %outf% scene_effects_wet_frag_spv
del /Q "%tmpf%"

"%cl%" -S frag -V -DOVA_WET_REFLECTIONS -DOVA_SSR_MATERIAL -o "%tmpf%" scene_effects.frag
"%bh%" "%tmpf%" %outf% scene_effects_material_frag_spv
del /Q "%tmpf%"

"%cl%" -S frag -V -DOVA_WET_REFLECTIONS -DOVA_SSR_MATERIAL -DOVA_SSR_MATERIAL_MSAA -o "%tmpf%" scene_effects.frag
"%bh%" "%tmpf%" %outf% scene_effects_material_msaa_frag_spv
del /Q "%tmpf%"

"%cl%" -S frag -V -DOVA_PLAYER_VELOCITY -o "%tmpf%" scene_effects.frag
"%bh%" "%tmpf%" %outf% scene_effects_velocity_frag_spv
del /Q "%tmpf%"

"%cl%" -S frag -V -DOVA_PLAYER_VELOCITY -DOVA_WET_REFLECTIONS -o "%tmpf%" scene_effects.frag
"%bh%" "%tmpf%" %outf% scene_effects_wet_velocity_frag_spv
del /Q "%tmpf%"

"%cl%" -S frag -V -DOVA_PLAYER_VELOCITY -DOVA_WET_REFLECTIONS -DOVA_SSR_MATERIAL -o "%tmpf%" scene_effects.frag
"%bh%" "%tmpf%" %outf% scene_effects_material_velocity_frag_spv
del /Q "%tmpf%"

"%cl%" -S frag -V -DOVA_PLAYER_VELOCITY_MSAA -o "%tmpf%" player_velocity.frag
"%bh%" "%tmpf%" %outf% player_velocity_msaa_frag_spv
del /Q "%tmpf%"

"%cl%" -S frag -V -DOVA_PLAYER_VELOCITY_MSAA -DOVA_PLAYER_VELOCITY -o "%tmpf%" scene_effects.frag
"%bh%" "%tmpf%" %outf% scene_effects_velocity_msaa_frag_spv
del /Q "%tmpf%"

"%cl%" -S frag -V -DOVA_PLAYER_VELOCITY_MSAA -DOVA_PLAYER_VELOCITY -DOVA_WET_REFLECTIONS -o "%tmpf%" scene_effects.frag
"%bh%" "%tmpf%" %outf% scene_effects_wet_velocity_msaa_frag_spv
del /Q "%tmpf%"

"%cl%" -S frag -V -DOVA_PLAYER_VELOCITY_MSAA -DOVA_PLAYER_VELOCITY -DOVA_WET_REFLECTIONS -DOVA_SSR_MATERIAL -DOVA_SSR_MATERIAL_MSAA -o "%tmpf%" scene_effects.frag
"%bh%" "%tmpf%" %outf% scene_effects_material_velocity_msaa_frag_spv
del /Q "%tmpf%"

@rem compile lighting shader variations from templates

"%cl%" -S vert -V -o "%tmpf%" light_vert.tmpl
"%bh%" "%tmpf%" %outf% vert_light

"%cl%" -S vert -V -o "%tmpf%" light_vert.tmpl -DUSE_FOG
"%bh%" "%tmpf%" %outf% vert_light_fog

"%cl%" -S frag -V -o "%tmpf%" light_frag.tmpl
"%bh%" "%tmpf%" %outf% frag_light

"%cl%" -S frag -V -o "%tmpf%" light_frag.tmpl -DUSE_FOG 
"%bh%" "%tmpf%" %outf% frag_light_fog

"%cl%" -S frag -V -o "%tmpf%" light_frag.tmpl -DUSE_LINE
"%bh%" "%tmpf%" %outf% frag_light_line

"%cl%" -S frag -V -o "%tmpf%" light_frag.tmpl -DUSE_LINE -DUSE_FOG
"%bh%" "%tmpf%" %outf% frag_light_line_fog

"%cl%" -S frag -V -o "%tmpf%" light_frag.tmpl -DUSE_WORLD_NORMAL_MAP
"%bh%" "%tmpf%" %outf% frag_light_world_normal

"%cl%" -S frag -V -o "%tmpf%" light_frag.tmpl -DUSE_WORLD_NORMAL_MAP -DUSE_FOG
"%bh%" "%tmpf%" %outf% frag_light_world_normal_fog

"%cl%" -S frag -V -o "%tmpf%" light_frag.tmpl -DUSE_WORLD_NORMAL_MAP -DUSE_LINE
"%bh%" "%tmpf%" %outf% frag_light_line_world_normal

"%cl%" -S frag -V -o "%tmpf%" light_frag.tmpl -DUSE_WORLD_NORMAL_MAP -DUSE_LINE -DUSE_FOG
"%bh%" "%tmpf%" %outf% frag_light_line_world_normal_fog

"%cl%" -S frag -V -o "%tmpf%" light_frag.tmpl -DUSE_WORLD_NORMAL_MAP -DUSE_WORLD_PBR_MAP
"%bh%" "%tmpf%" %outf% frag_light_world_pbr

"%cl%" -S frag -V -o "%tmpf%" light_frag.tmpl -DUSE_WORLD_NORMAL_MAP -DUSE_WORLD_PBR_MAP -DUSE_FOG
"%bh%" "%tmpf%" %outf% frag_light_world_pbr_fog

"%cl%" -S frag -V -o "%tmpf%" light_frag.tmpl -DUSE_WORLD_NORMAL_MAP -DUSE_WORLD_PBR_MAP -DUSE_LINE
"%bh%" "%tmpf%" %outf% frag_light_line_world_pbr

"%cl%" -S frag -V -o "%tmpf%" light_frag.tmpl -DUSE_WORLD_NORMAL_MAP -DUSE_WORLD_PBR_MAP -DUSE_LINE -DUSE_FOG
"%bh%" "%tmpf%" %outf% frag_light_line_world_pbr_fog

"%cl%" -S frag -V -o "%tmpf%" light_frag.tmpl -DUSE_WORLD_NORMAL_MAP -DUSE_WORLD_PBR_MAP -DUSE_WORLD_PBR_F0
"%bh%" "%tmpf%" %outf% frag_light_world_pbr_specular

"%cl%" -S frag -V -o "%tmpf%" light_frag.tmpl -DUSE_WORLD_NORMAL_MAP -DUSE_WORLD_PBR_MAP -DUSE_FOG -DUSE_WORLD_PBR_F0
"%bh%" "%tmpf%" %outf% frag_light_world_pbr_fog_specular

"%cl%" -S frag -V -o "%tmpf%" light_frag.tmpl -DUSE_WORLD_NORMAL_MAP -DUSE_WORLD_PBR_MAP -DUSE_LINE -DUSE_WORLD_PBR_F0
"%bh%" "%tmpf%" %outf% frag_light_line_world_pbr_specular

"%cl%" -S frag -V -o "%tmpf%" light_frag.tmpl -DUSE_WORLD_NORMAL_MAP -DUSE_WORLD_PBR_MAP -DUSE_LINE -DUSE_FOG -DUSE_WORLD_PBR_F0
"%bh%" "%tmpf%" %outf% frag_light_line_world_pbr_fog_specular

"%cl%" -S frag -V -o "%tmpf%" light_frag.tmpl -DUSE_WORLD_NORMAL_MAP -DUSE_WORLD_PBR_MAP -DUSE_WORLD_LIGHT_PARALLAX
"%bh%" "%tmpf%" %outf% frag_light_world_pbr_parallax

"%cl%" -S frag -V -o "%tmpf%" light_frag.tmpl -DUSE_WORLD_NORMAL_MAP -DUSE_WORLD_PBR_MAP -DUSE_FOG -DUSE_WORLD_LIGHT_PARALLAX
"%bh%" "%tmpf%" %outf% frag_light_world_pbr_fog_parallax

"%cl%" -S frag -V -o "%tmpf%" light_frag.tmpl -DUSE_WORLD_NORMAL_MAP -DUSE_WORLD_PBR_MAP -DUSE_LINE -DUSE_WORLD_LIGHT_PARALLAX
"%bh%" "%tmpf%" %outf% frag_light_line_world_pbr_parallax

"%cl%" -S frag -V -o "%tmpf%" light_frag.tmpl -DUSE_WORLD_NORMAL_MAP -DUSE_WORLD_PBR_MAP -DUSE_LINE -DUSE_FOG -DUSE_WORLD_LIGHT_PARALLAX
"%bh%" "%tmpf%" %outf% frag_light_line_world_pbr_fog_parallax

"%cl%" -S frag -V -o "%tmpf%" light_frag.tmpl -DUSE_WORLD_NORMAL_MAP -DUSE_WORLD_PBR_MAP -DUSE_WORLD_PBR_F0 -DUSE_WORLD_LIGHT_PARALLAX
"%bh%" "%tmpf%" %outf% frag_light_world_pbr_specular_parallax

"%cl%" -S frag -V -o "%tmpf%" light_frag.tmpl -DUSE_WORLD_NORMAL_MAP -DUSE_WORLD_PBR_MAP -DUSE_FOG -DUSE_WORLD_PBR_F0 -DUSE_WORLD_LIGHT_PARALLAX
"%bh%" "%tmpf%" %outf% frag_light_world_pbr_fog_specular_parallax

"%cl%" -S frag -V -o "%tmpf%" light_frag.tmpl -DUSE_WORLD_NORMAL_MAP -DUSE_WORLD_PBR_MAP -DUSE_LINE -DUSE_WORLD_PBR_F0 -DUSE_WORLD_LIGHT_PARALLAX
"%bh%" "%tmpf%" %outf% frag_light_line_world_pbr_specular_parallax

"%cl%" -S frag -V -o "%tmpf%" light_frag.tmpl -DUSE_WORLD_NORMAL_MAP -DUSE_WORLD_PBR_MAP -DUSE_LINE -DUSE_FOG -DUSE_WORLD_PBR_F0 -DUSE_WORLD_LIGHT_PARALLAX
"%bh%" "%tmpf%" %outf% frag_light_line_world_pbr_fog_specular_parallax

@rem compile generic shader variations from templates

"%cl%" -S frag -V -o "%tmpf%" world_reflection.frag
"%bh%" "%tmpf%" %outf% frag_world_reflection
"%cl%" -S frag -V -o "%tmpf%" world_reflection.frag -DUSE_FOG
"%bh%" "%tmpf%" %outf% frag_world_reflection_fog
"%cl%" -S frag -V -o "%tmpf%" world_reflection.frag -DUSE_WORLD_PROBE_NORMAL
"%bh%" "%tmpf%" %outf% frag_world_reflection_normal
"%cl%" -S frag -V -o "%tmpf%" world_reflection.frag -DUSE_WORLD_PROBE_NORMAL -DUSE_FOG
"%bh%" "%tmpf%" %outf% frag_world_reflection_normal_fog
"%cl%" -S frag -V -o "%tmpf%" world_reflection.frag -DOVA_SSR_PROBE
"%bh%" "%tmpf%" %outf% frag_world_probe_contribution
"%cl%" -S frag -V -o "%tmpf%" world_reflection.frag -DOVA_SSR_PROBE -DUSE_FOG
"%bh%" "%tmpf%" %outf% frag_world_probe_contribution_fog
"%cl%" -S frag -V -o "%tmpf%" world_reflection.frag -DOVA_SSR_PROBE -DUSE_WORLD_PROBE_NORMAL
"%bh%" "%tmpf%" %outf% frag_world_probe_contribution_normal
"%cl%" -S frag -V -o "%tmpf%" world_reflection.frag -DOVA_SSR_PROBE -DUSE_WORLD_PROBE_NORMAL -DUSE_FOG
"%bh%" "%tmpf%" %outf% frag_world_probe_contribution_normal_fog
"%cl%" -S frag -V -o "%tmpf%" world_reflection.frag -DOVA_SSR_PROBE -DOVA_SSR_PROBE_MSAA
"%bh%" "%tmpf%" %outf% frag_world_probe_contribution_msaa
"%cl%" -S frag -V -o "%tmpf%" world_reflection.frag -DOVA_SSR_PROBE -DOVA_SSR_PROBE_MSAA -DUSE_FOG
"%bh%" "%tmpf%" %outf% frag_world_probe_contribution_msaa_fog
"%cl%" -S frag -V -o "%tmpf%" world_reflection.frag -DOVA_SSR_PROBE -DOVA_SSR_PROBE_MSAA -DUSE_WORLD_PROBE_NORMAL
"%bh%" "%tmpf%" %outf% frag_world_probe_contribution_msaa_normal
"%cl%" -S frag -V -o "%tmpf%" world_reflection.frag -DOVA_SSR_PROBE -DOVA_SSR_PROBE_MSAA -DUSE_WORLD_PROBE_NORMAL -DUSE_FOG
"%bh%" "%tmpf%" %outf% frag_world_probe_contribution_msaa_normal_fog
"%cl%" -S frag -V -o "%tmpf%" world_reflection.frag -DUSE_WORLD_PROBE_SPECULAR
"%bh%" "%tmpf%" %outf% frag_world_reflection_specular
"%cl%" -S frag -V -o "%tmpf%" world_reflection.frag -DUSE_FOG -DUSE_WORLD_PROBE_SPECULAR
"%bh%" "%tmpf%" %outf% frag_world_reflection_fog_specular
"%cl%" -S frag -V -o "%tmpf%" world_reflection.frag -DUSE_WORLD_PROBE_NORMAL -DUSE_WORLD_PROBE_SPECULAR
"%bh%" "%tmpf%" %outf% frag_world_reflection_normal_specular
"%cl%" -S frag -V -o "%tmpf%" world_reflection.frag -DUSE_WORLD_PROBE_NORMAL -DUSE_WORLD_PROBE_SPECULAR -DUSE_FOG
"%bh%" "%tmpf%" %outf% frag_world_reflection_normal_fog_specular
"%cl%" -S frag -V -o "%tmpf%" world_reflection.frag -DOVA_SSR_PROBE -DUSE_WORLD_PROBE_SPECULAR
"%bh%" "%tmpf%" %outf% frag_world_probe_contribution_specular
"%cl%" -S frag -V -o "%tmpf%" world_reflection.frag -DOVA_SSR_PROBE -DUSE_FOG -DUSE_WORLD_PROBE_SPECULAR
"%bh%" "%tmpf%" %outf% frag_world_probe_contribution_fog_specular
"%cl%" -S frag -V -o "%tmpf%" world_reflection.frag -DOVA_SSR_PROBE -DUSE_WORLD_PROBE_NORMAL -DUSE_WORLD_PROBE_SPECULAR
"%bh%" "%tmpf%" %outf% frag_world_probe_contribution_normal_specular
"%cl%" -S frag -V -o "%tmpf%" world_reflection.frag -DOVA_SSR_PROBE -DUSE_WORLD_PROBE_NORMAL -DUSE_WORLD_PROBE_SPECULAR -DUSE_FOG
"%bh%" "%tmpf%" %outf% frag_world_probe_contribution_normal_fog_specular
"%cl%" -S frag -V -o "%tmpf%" world_reflection.frag -DOVA_SSR_PROBE -DOVA_SSR_PROBE_MSAA -DUSE_WORLD_PROBE_SPECULAR
"%bh%" "%tmpf%" %outf% frag_world_probe_contribution_msaa_specular
"%cl%" -S frag -V -o "%tmpf%" world_reflection.frag -DOVA_SSR_PROBE -DOVA_SSR_PROBE_MSAA -DUSE_FOG -DUSE_WORLD_PROBE_SPECULAR
"%bh%" "%tmpf%" %outf% frag_world_probe_contribution_msaa_fog_specular
"%cl%" -S frag -V -o "%tmpf%" world_reflection.frag -DOVA_SSR_PROBE -DOVA_SSR_PROBE_MSAA -DUSE_WORLD_PROBE_NORMAL -DUSE_WORLD_PROBE_SPECULAR
"%bh%" "%tmpf%" %outf% frag_world_probe_contribution_msaa_normal_specular
"%cl%" -S frag -V -o "%tmpf%" world_reflection.frag -DOVA_SSR_PROBE -DOVA_SSR_PROBE_MSAA -DUSE_WORLD_PROBE_NORMAL -DUSE_WORLD_PROBE_SPECULAR -DUSE_FOG
"%bh%" "%tmpf%" %outf% frag_world_probe_contribution_msaa_normal_fog_specular
"%cl%" -S frag -V -o "%tmpf%" world_reflection.frag -DUSE_WORLD_PROBE_PARALLAX
"%bh%" "%tmpf%" %outf% frag_world_reflection_parallax
"%cl%" -S frag -V -o "%tmpf%" world_reflection.frag -DUSE_FOG -DUSE_WORLD_PROBE_PARALLAX
"%bh%" "%tmpf%" %outf% frag_world_reflection_fog_parallax
"%cl%" -S frag -V -o "%tmpf%" world_reflection.frag -DUSE_WORLD_PROBE_NORMAL -DUSE_WORLD_PROBE_PARALLAX
"%bh%" "%tmpf%" %outf% frag_world_reflection_normal_parallax
"%cl%" -S frag -V -o "%tmpf%" world_reflection.frag -DUSE_WORLD_PROBE_NORMAL -DUSE_WORLD_PROBE_PARALLAX -DUSE_FOG
"%bh%" "%tmpf%" %outf% frag_world_reflection_normal_fog_parallax
"%cl%" -S frag -V -o "%tmpf%" world_reflection.frag -DOVA_SSR_PROBE -DUSE_WORLD_PROBE_PARALLAX
"%bh%" "%tmpf%" %outf% frag_world_probe_contribution_parallax
"%cl%" -S frag -V -o "%tmpf%" world_reflection.frag -DOVA_SSR_PROBE -DUSE_FOG -DUSE_WORLD_PROBE_PARALLAX
"%bh%" "%tmpf%" %outf% frag_world_probe_contribution_fog_parallax
"%cl%" -S frag -V -o "%tmpf%" world_reflection.frag -DOVA_SSR_PROBE -DUSE_WORLD_PROBE_NORMAL -DUSE_WORLD_PROBE_PARALLAX
"%bh%" "%tmpf%" %outf% frag_world_probe_contribution_normal_parallax
"%cl%" -S frag -V -o "%tmpf%" world_reflection.frag -DOVA_SSR_PROBE -DUSE_WORLD_PROBE_NORMAL -DUSE_WORLD_PROBE_PARALLAX -DUSE_FOG
"%bh%" "%tmpf%" %outf% frag_world_probe_contribution_normal_fog_parallax
"%cl%" -S frag -V -o "%tmpf%" world_reflection.frag -DOVA_SSR_PROBE -DOVA_SSR_PROBE_MSAA -DUSE_WORLD_PROBE_PARALLAX
"%bh%" "%tmpf%" %outf% frag_world_probe_contribution_msaa_parallax
"%cl%" -S frag -V -o "%tmpf%" world_reflection.frag -DOVA_SSR_PROBE -DOVA_SSR_PROBE_MSAA -DUSE_FOG -DUSE_WORLD_PROBE_PARALLAX
"%bh%" "%tmpf%" %outf% frag_world_probe_contribution_msaa_fog_parallax
"%cl%" -S frag -V -o "%tmpf%" world_reflection.frag -DOVA_SSR_PROBE -DOVA_SSR_PROBE_MSAA -DUSE_WORLD_PROBE_NORMAL -DUSE_WORLD_PROBE_PARALLAX
"%bh%" "%tmpf%" %outf% frag_world_probe_contribution_msaa_normal_parallax
"%cl%" -S frag -V -o "%tmpf%" world_reflection.frag -DOVA_SSR_PROBE -DOVA_SSR_PROBE_MSAA -DUSE_WORLD_PROBE_NORMAL -DUSE_WORLD_PROBE_PARALLAX -DUSE_FOG
"%bh%" "%tmpf%" %outf% frag_world_probe_contribution_msaa_normal_fog_parallax
"%cl%" -S frag -V -o "%tmpf%" world_reflection.frag -DUSE_WORLD_PROBE_SPECULAR -DUSE_WORLD_PROBE_PARALLAX
"%bh%" "%tmpf%" %outf% frag_world_reflection_specular_parallax
"%cl%" -S frag -V -o "%tmpf%" world_reflection.frag -DUSE_FOG -DUSE_WORLD_PROBE_SPECULAR -DUSE_WORLD_PROBE_PARALLAX
"%bh%" "%tmpf%" %outf% frag_world_reflection_fog_specular_parallax
"%cl%" -S frag -V -o "%tmpf%" world_reflection.frag -DUSE_WORLD_PROBE_NORMAL -DUSE_WORLD_PROBE_SPECULAR -DUSE_WORLD_PROBE_PARALLAX
"%bh%" "%tmpf%" %outf% frag_world_reflection_normal_specular_parallax
"%cl%" -S frag -V -o "%tmpf%" world_reflection.frag -DUSE_WORLD_PROBE_NORMAL -DUSE_WORLD_PROBE_SPECULAR -DUSE_WORLD_PROBE_PARALLAX -DUSE_FOG
"%bh%" "%tmpf%" %outf% frag_world_reflection_normal_fog_specular_parallax
"%cl%" -S frag -V -o "%tmpf%" world_reflection.frag -DOVA_SSR_PROBE -DUSE_WORLD_PROBE_SPECULAR -DUSE_WORLD_PROBE_PARALLAX
"%bh%" "%tmpf%" %outf% frag_world_probe_contribution_specular_parallax
"%cl%" -S frag -V -o "%tmpf%" world_reflection.frag -DOVA_SSR_PROBE -DUSE_FOG -DUSE_WORLD_PROBE_SPECULAR -DUSE_WORLD_PROBE_PARALLAX
"%bh%" "%tmpf%" %outf% frag_world_probe_contribution_fog_specular_parallax
"%cl%" -S frag -V -o "%tmpf%" world_reflection.frag -DOVA_SSR_PROBE -DUSE_WORLD_PROBE_NORMAL -DUSE_WORLD_PROBE_SPECULAR -DUSE_WORLD_PROBE_PARALLAX
"%bh%" "%tmpf%" %outf% frag_world_probe_contribution_normal_specular_parallax
"%cl%" -S frag -V -o "%tmpf%" world_reflection.frag -DOVA_SSR_PROBE -DUSE_WORLD_PROBE_NORMAL -DUSE_WORLD_PROBE_SPECULAR -DUSE_WORLD_PROBE_PARALLAX -DUSE_FOG
"%bh%" "%tmpf%" %outf% frag_world_probe_contribution_normal_fog_specular_parallax
"%cl%" -S frag -V -o "%tmpf%" world_reflection.frag -DOVA_SSR_PROBE -DOVA_SSR_PROBE_MSAA -DUSE_WORLD_PROBE_SPECULAR -DUSE_WORLD_PROBE_PARALLAX
"%bh%" "%tmpf%" %outf% frag_world_probe_contribution_msaa_specular_parallax
"%cl%" -S frag -V -o "%tmpf%" world_reflection.frag -DOVA_SSR_PROBE -DOVA_SSR_PROBE_MSAA -DUSE_FOG -DUSE_WORLD_PROBE_SPECULAR -DUSE_WORLD_PROBE_PARALLAX
"%bh%" "%tmpf%" %outf% frag_world_probe_contribution_msaa_fog_specular_parallax
"%cl%" -S frag -V -o "%tmpf%" world_reflection.frag -DOVA_SSR_PROBE -DOVA_SSR_PROBE_MSAA -DUSE_WORLD_PROBE_NORMAL -DUSE_WORLD_PROBE_SPECULAR -DUSE_WORLD_PROBE_PARALLAX
"%bh%" "%tmpf%" %outf% frag_world_probe_contribution_msaa_normal_specular_parallax
"%cl%" -S frag -V -o "%tmpf%" world_reflection.frag -DOVA_SSR_PROBE -DOVA_SSR_PROBE_MSAA -DUSE_WORLD_PROBE_NORMAL -DUSE_WORLD_PROBE_SPECULAR -DUSE_WORLD_PROBE_PARALLAX -DUSE_FOG
"%bh%" "%tmpf%" %outf% frag_world_probe_contribution_msaa_normal_fog_specular_parallax
"%cl%" -S frag -V -o "%tmpf%" world_reflection.frag -DUSE_MODEL
"%bh%" "%tmpf%" %outf% frag_model_reflection
"%cl%" -S frag -V -o "%tmpf%" world_reflection.frag -DUSE_MODEL -DUSE_FOG
"%bh%" "%tmpf%" %outf% frag_model_reflection_fog
"%cl%" -S frag -V -o "%tmpf%" world_reflection.frag -DUSE_MODEL -DUSE_WORLD_PROBE_SPECULAR
"%bh%" "%tmpf%" %outf% frag_model_reflection_specular
"%cl%" -S frag -V -o "%tmpf%" world_reflection.frag -DUSE_MODEL -DUSE_FOG -DUSE_WORLD_PROBE_SPECULAR
"%bh%" "%tmpf%" %outf% frag_model_reflection_fog_specular

@rem Authored lightmapped BSP parallax. Lightmap UVs stay fixed.
"%cl%" -S vert -V -o "%tmpf%" gen_vert.tmpl -DUSE_TX1 -DUSE_CLX_IDENT -DUSE_WORLD_PARALLAX
"%bh%" "%tmpf%" %outf% vert_world_parallax
"%cl%" -S vert -V -o "%tmpf%" gen_vert.tmpl -DUSE_TX1 -DUSE_CLX_IDENT -DUSE_WORLD_PARALLAX -DUSE_FOG
"%bh%" "%tmpf%" %outf% vert_world_parallax_fog
"%cl%" -S frag -V -o "%tmpf%" gen_frag.tmpl -DUSE_TX1 -DUSE_CLX_IDENT -DUSE_WORLD_PARALLAX
"%bh%" "%tmpf%" %outf% frag_world_parallax
"%cl%" -S frag -V -o "%tmpf%" gen_frag.tmpl -DUSE_TX1 -DUSE_CLX_IDENT -DUSE_WORLD_PARALLAX -DUSE_FOG
"%bh%" "%tmpf%" %outf% frag_world_parallax_fog
"%cl%" -S frag -V -o "%tmpf%" gen_frag.tmpl -DUSE_TX1 -DUSE_CLX_IDENT -DUSE_WORLD_PARALLAX -DUSE_WORLD_PARALLAX_AO
"%bh%" "%tmpf%" %outf% frag_world_parallax_ao
"%cl%" -S frag -V -o "%tmpf%" gen_frag.tmpl -DUSE_TX1 -DUSE_CLX_IDENT -DUSE_WORLD_PARALLAX -DUSE_WORLD_PARALLAX_AO -DUSE_FOG
"%bh%" "%tmpf%" %outf% frag_world_parallax_ao_fog
"%cl%" -S frag -V -o "%tmpf%" gen_frag.tmpl -DUSE_TX1 -DUSE_CLX_IDENT -DUSE_WORLD_PARALLAX -DUSE_WORLD_BAKED_DIRECTION
"%bh%" "%tmpf%" %outf% frag_world_baked_direction
"%cl%" -S frag -V -o "%tmpf%" gen_frag.tmpl -DUSE_TX1 -DUSE_CLX_IDENT -DUSE_WORLD_PARALLAX -DUSE_WORLD_BAKED_DIRECTION -DUSE_FOG
"%bh%" "%tmpf%" %outf% frag_world_baked_direction_fog
"%cl%" -S frag -V -o "%tmpf%" gen_frag.tmpl -DUSE_TX1 -DUSE_CLX_IDENT -DUSE_WORLD_PARALLAX -DUSE_WORLD_BAKED_DIRECTION -DUSE_WORLD_BAKED_DIRECTION_AO
"%bh%" "%tmpf%" %outf% frag_world_baked_direction_ao
"%cl%" -S frag -V -o "%tmpf%" gen_frag.tmpl -DUSE_TX1 -DUSE_CLX_IDENT -DUSE_WORLD_PARALLAX -DUSE_WORLD_BAKED_DIRECTION -DUSE_WORLD_BAKED_DIRECTION_AO -DUSE_FOG
"%bh%" "%tmpf%" %outf% frag_world_baked_direction_ao_fog

@rem Authored opaque entity material and fog variants.
"%cl%" -S vert -V -o "%tmpf%" gen_vert.tmpl -DUSE_CLX_IDENT -DUSE_ENTITY_MATERIAL
"%bh%" "%tmpf%" %outf% vert_entity_material
"%cl%" -S vert -V -o "%tmpf%" gen_vert.tmpl -DUSE_CLX_IDENT -DUSE_ENTITY_MATERIAL -DUSE_FOG
"%bh%" "%tmpf%" %outf% vert_entity_material_fog
"%cl%" -S frag -V -Os -o "%tmpf%" gen_frag.tmpl -DUSE_CLX_IDENT -DUSE_ATEST -DUSE_ENTITY_MATERIAL
"%bh%" "%tmpf%" %outf% frag_entity_material
"%cl%" -S frag -V -Os -o "%tmpf%" gen_frag.tmpl -DUSE_CLX_IDENT -DUSE_ATEST -DUSE_ENTITY_MATERIAL -DUSE_FOG
"%bh%" "%tmpf%" %outf% frag_entity_material_fog
"%cl%" -S frag -V -Os -o "%tmpf%" gen_frag.tmpl -DUSE_CLX_IDENT -DUSE_ATEST -DUSE_ENTITY_MATERIAL -DUSE_ENTITY_F0
"%bh%" "%tmpf%" %outf% frag_entity_material_specular
"%cl%" -S frag -V -Os -o "%tmpf%" gen_frag.tmpl -DUSE_CLX_IDENT -DUSE_ATEST -DUSE_ENTITY_MATERIAL -DUSE_FOG -DUSE_ENTITY_F0
"%bh%" "%tmpf%" %outf% frag_entity_material_fog_specular
"%cl%" -S frag -V -Os -o "%tmpf%" gen_frag.tmpl -DUSE_CLX_IDENT -DUSE_ATEST -DUSE_ENTITY_MATERIAL -DMODEL_AO_SET=5
"%bh%" "%tmpf%" %outf% frag_entity_material_ao
"%cl%" -S frag -V -Os -o "%tmpf%" gen_frag.tmpl -DUSE_CLX_IDENT -DUSE_ATEST -DUSE_ENTITY_MATERIAL -DUSE_FOG -DMODEL_AO_SET=5
"%bh%" "%tmpf%" %outf% frag_entity_material_fog_ao
"%cl%" -S frag -V -Os -o "%tmpf%" gen_frag.tmpl -DUSE_CLX_IDENT -DUSE_ATEST -DUSE_ENTITY_MATERIAL -DUSE_ENTITY_F0 -DMODEL_AO_SET=6
"%bh%" "%tmpf%" %outf% frag_entity_material_specular_ao
"%cl%" -S frag -V -Os -o "%tmpf%" gen_frag.tmpl -DUSE_CLX_IDENT -DUSE_ATEST -DUSE_ENTITY_MATERIAL -DUSE_FOG -DUSE_ENTITY_F0 -DMODEL_AO_SET=6
"%bh%" "%tmpf%" %outf% frag_entity_material_fog_specular_ao

@rem single-texture vertex

"%cl%" -S vert -V -o "%tmpf%" gen_vert.tmpl
"%bh%" "%tmpf%" %outf% vert_tx0

"%cl%" -S vert -V -o "%tmpf%" gen_vert.tmpl -DUSE_FOG
"%bh%" "%tmpf%" %outf% vert_tx0_fog

"%cl%" -S vert -V -o "%tmpf%" gen_vert.tmpl -DUSE_ENV
"%bh%" "%tmpf%" %outf% vert_tx0_env

"%cl%" -S vert -V -o "%tmpf%" gen_vert.tmpl -DUSE_FOG -DUSE_ENV
"%bh%" "%tmpf%" %outf% vert_tx0_env_fog

@rem single-texture vertex, identity (1.0) colors 

"%cl%" -S vert -V -o "%tmpf%" gen_vert.tmpl -DUSE_CLX_IDENT
"%bh%" "%tmpf%" %outf% vert_tx0_ident1

"%cl%" -S vert -V -o "%tmpf%" gen_vert.tmpl -DUSE_CLX_IDENT -DUSE_FOG
"%bh%" "%tmpf%" %outf% vert_tx0_ident1_fog

"%cl%" -S vert -V -o "%tmpf%" gen_vert.tmpl -DUSE_CLX_IDENT -DUSE_ENV
"%bh%" "%tmpf%" %outf% vert_tx0_ident1_env

"%cl%" -S vert -V -o "%tmpf%" gen_vert.tmpl -DUSE_CLX_IDENT -DUSE_FOG -DUSE_ENV
"%bh%" "%tmpf%" %outf% vert_tx0_ident1_env_fog

@rem single-texture vertex with fixed (rgb+a) colors

"%cl%" -S vert -V -o "%tmpf%" gen_vert.tmpl -DUSE_FIXED_COLOR
"%bh%" "%tmpf%" %outf% vert_tx0_fixed

"%cl%" -S vert -V -o "%tmpf%" gen_vert.tmpl -DUSE_FIXED_COLOR -DUSE_FOG
"%bh%" "%tmpf%" %outf% vert_tx0_fixed_fog

"%cl%" -S vert -V -o "%tmpf%" gen_vert.tmpl -DUSE_FIXED_COLOR -DUSE_ENV
"%bh%" "%tmpf%" %outf% vert_tx0_fixed_env

"%cl%" -S vert -V -o "%tmpf%" gen_vert.tmpl -DUSE_FIXED_COLOR -DUSE_FOG -DUSE_ENV
"%bh%" "%tmpf%" %outf% vert_tx0_fixed_env_fog

@rem double-texture vertex

"%cl%" -S vert -V -o "%tmpf%" gen_vert.tmpl -DUSE_TX1
"%bh%" "%tmpf%" %outf% vert_tx1

"%cl%" -S vert -V -o "%tmpf%" gen_vert.tmpl -DUSE_TX1 -DUSE_FOG
"%bh%" "%tmpf%" %outf% vert_tx1_fog

"%cl%" -S vert -V -o "%tmpf%" gen_vert.tmpl -DUSE_TX1 -DUSE_ENV
"%bh%" "%tmpf%" %outf% vert_tx1_env

"%cl%" -S vert -V -o "%tmpf%" gen_vert.tmpl -DUSE_TX1 -DUSE_FOG -DUSE_ENV
"%bh%" "%tmpf%" %outf% vert_tx1_env_fog

@rem double-texture vertex, identity (1.0) colors 

"%cl%" -S vert -V -o "%tmpf%" gen_vert.tmpl -DUSE_CLX_IDENT -DUSE_TX1
"%bh%" "%tmpf%" %outf% vert_tx1_ident1

"%cl%" -S vert -V -o "%tmpf%" gen_vert.tmpl -DUSE_CLX_IDENT -DUSE_TX1 -DUSE_FOG
"%bh%" "%tmpf%" %outf% vert_tx1_ident1_fog

"%cl%" -S vert -V -o "%tmpf%" gen_vert.tmpl -DUSE_CLX_IDENT -DUSE_TX1 -DUSE_ENV
"%bh%" "%tmpf%" %outf% vert_tx1_ident1_env

"%cl%" -S vert -V -o "%tmpf%" gen_vert.tmpl -DUSE_CLX_IDENT -DUSE_TX1 -DUSE_FOG -DUSE_ENV
"%bh%" "%tmpf%" %outf% vert_tx1_ident1_env_fog

@rem double-texture vertex, fixed (rgb+a) colors 

"%cl%" -S vert -V -o "%tmpf%" gen_vert.tmpl -DUSE_FIXED_COLOR -DUSE_TX1
"%bh%" "%tmpf%" %outf% vert_tx1_fixed

"%cl%" -S vert -V -o "%tmpf%" gen_vert.tmpl -DUSE_FIXED_COLOR -DUSE_TX1 -DUSE_FOG
"%bh%" "%tmpf%" %outf% vert_tx1_fixed_fog

"%cl%" -S vert -V -o "%tmpf%" gen_vert.tmpl -DUSE_FIXED_COLOR -DUSE_TX1 -DUSE_ENV
"%bh%" "%tmpf%" %outf% vert_tx1_fixed_env

"%cl%" -S vert -V -o "%tmpf%" gen_vert.tmpl -DUSE_FIXED_COLOR -DUSE_TX1 -DUSE_FOG -DUSE_ENV
"%bh%" "%tmpf%" %outf% vert_tx1_fixed_env_fog

@rem double-texture vertex, non-identical colors

"%cl%" -S vert -V -o "%tmpf%" gen_vert.tmpl -DUSE_CL1 -DUSE_TX1
"%bh%" "%tmpf%" %outf% vert_tx1_cl

"%cl%" -S vert -V -o "%tmpf%" gen_vert.tmpl -DUSE_CL1 -DUSE_TX1 -DUSE_FOG
"%bh%" "%tmpf%" %outf% vert_tx1_cl_fog

"%cl%" -S vert -V -o "%tmpf%" gen_vert.tmpl -DUSE_CL1 -DUSE_TX1 -DUSE_ENV
"%bh%" "%tmpf%" %outf% vert_tx1_cl_env

"%cl%" -S vert -V -o "%tmpf%" gen_vert.tmpl -DUSE_CL1 -DUSE_TX1 -DUSE_ENV -DUSE_FOG
"%bh%" "%tmpf%" %outf% vert_tx1_cl_env_fog

@rem triple-texture vertex

"%cl%" -S vert -V -o "%tmpf%" gen_vert.tmpl -DUSE_TX2
"%bh%" "%tmpf%" %outf% vert_tx2

"%cl%" -S vert -V -o "%tmpf%" gen_vert.tmpl -DUSE_TX2 -DUSE_FOG
"%bh%" "%tmpf%" %outf% vert_tx2_fog

"%cl%" -S vert -V -o "%tmpf%" gen_vert.tmpl -DUSE_TX2 -DUSE_ENV
"%bh%" "%tmpf%" %outf% vert_tx2_env

"%cl%" -S vert -V -o "%tmpf%" gen_vert.tmpl -DUSE_TX2 -DUSE_ENV -DUSE_FOG
"%bh%" "%tmpf%" %outf% vert_tx2_env_fog

@rem triple-texture vertex, non-identical colors

"%cl%" -S vert -V -o "%tmpf%" gen_vert.tmpl -DUSE_CL2 -DUSE_TX2
"%bh%" "%tmpf%" %outf% vert_tx2_cl

"%cl%" -S vert -V -o "%tmpf%" gen_vert.tmpl -DUSE_CL2 -DUSE_TX2 -DUSE_FOG
"%bh%" "%tmpf%" %outf% vert_tx2_cl_fog

"%cl%" -S vert -V -o "%tmpf%" gen_vert.tmpl -DUSE_CL2 -DUSE_TX2 -DUSE_ENV
"%bh%" "%tmpf%" %outf% vert_tx2_cl_env

"%cl%" -S vert -V -o "%tmpf%" gen_vert.tmpl -DUSE_CL2 -DUSE_TX2 -DUSE_ENV -DUSE_FOG
"%bh%" "%tmpf%" %outf% vert_tx2_cl_env_fog

@rem single-texture fragment, generic

"%cl%" -S frag -V -o "%tmpf%" gen_frag.tmpl -DUSE_ATEST
"%bh%" "%tmpf%" %outf% frag_tx0

"%cl%" -S frag -V -o "%tmpf%" gen_frag.tmpl -DUSE_ATEST -DUSE_FOG
"%bh%" "%tmpf%" %outf% frag_tx0_fog

@rem single-texture fragment, identity (1.0) color

"%cl%" -S frag -V -o "%tmpf%" gen_frag.tmpl -DUSE_CLX_IDENT -DUSE_ATEST
"%bh%" "%tmpf%" %outf% frag_tx0_ident1

"%cl%" -S frag -V -o "%tmpf%" gen_frag.tmpl -DUSE_CLX_IDENT -DUSE_ATEST -DUSE_FOG
"%bh%" "%tmpf%" %outf% frag_tx0_ident1_fog

@rem single-texture fragment, fixed (rgb+a) color

"%cl%" -S frag -V -o "%tmpf%" gen_frag.tmpl -DUSE_FIXED_COLOR -DUSE_ATEST
"%bh%" "%tmpf%" %outf% frag_tx0_fixed

"%cl%" -S frag -V -o "%tmpf%" gen_frag.tmpl -DUSE_FIXED_COLOR -DUSE_ATEST -DUSE_FOG
"%bh%" "%tmpf%" %outf% frag_tx0_fixed_fog

@rem single-texture fragment, entity color

"%cl%" -S frag -V -o "%tmpf%" gen_frag.tmpl -DUSE_ENT_COLOR -DUSE_ATEST
"%bh%" "%tmpf%" %outf% frag_tx0_ent

"%cl%" -S frag -V -o "%tmpf%" gen_frag.tmpl -DUSE_ENT_COLOR -DUSE_ATEST -DUSE_FOG
"%bh%" "%tmpf%" %outf% frag_tx0_ent_fog

@rem single-texture fragment, depth-fragment

"%cl%" -S frag -V -o "%tmpf%" gen_frag.tmpl -DUSE_CLX_IDENT -DUSE_ATEST -DUSE_DF
"%bh%" "%tmpf%" %outf% frag_tx0_df

@rem double-texture fragment

"%cl%" -S frag -V -o "%tmpf%" gen_frag.tmpl -DUSE_TX1
"%bh%" "%tmpf%" %outf% frag_tx1

"%cl%" -S frag -V -o "%tmpf%" gen_frag.tmpl -DUSE_TX1 -DUSE_FOG
"%bh%" "%tmpf%" %outf% frag_tx1_fog

@rem double-texture fragment, identity colors (1.0)

"%cl%" -S frag -V -o "%tmpf%" gen_frag.tmpl -DUSE_CLX_IDENT -DUSE_TX1
"%bh%" "%tmpf%" %outf% frag_tx1_ident1

"%cl%" -S frag -V -o "%tmpf%" gen_frag.tmpl -DUSE_CLX_IDENT -DUSE_TX1 -DUSE_FOG
"%bh%" "%tmpf%" %outf% frag_tx1_ident1_fog

"%cl%" -S frag -V -o "%tmpf%" gen_frag.tmpl -DUSE_CLX_IDENT -DUSE_TX1 -DUSE_WORLD_BAKED_PBR
"%bh%" "%tmpf%" %outf% frag_world_baked_pbr

"%cl%" -S frag -V -o "%tmpf%" gen_frag.tmpl -DUSE_CLX_IDENT -DUSE_TX1 -DUSE_WORLD_BAKED_PBR -DUSE_FOG
"%bh%" "%tmpf%" %outf% frag_world_baked_pbr_fog

"%cl%" -S frag -V -o "%tmpf%" gen_frag.tmpl -DUSE_TX2 -DUSE_WORLD_BAKED_PBR -DWORLD_BAKED_PBR_SET=5
"%bh%" "%tmpf%" %outf% frag_world_pbr_ao

"%cl%" -S frag -V -o "%tmpf%" gen_frag.tmpl -DUSE_TX2 -DUSE_FOG -DUSE_WORLD_BAKED_PBR -DWORLD_BAKED_PBR_SET=5
"%bh%" "%tmpf%" %outf% frag_world_pbr_ao_fog

"%cl%" -S frag -V -o "%tmpf%" gen_frag.tmpl -DUSE_CLX_IDENT -DUSE_TX1 -DUSE_WORLD_PARALLAX -DUSE_WORLD_BAKED_PBR -DWORLD_BAKED_PBR_SET=5
"%bh%" "%tmpf%" %outf% frag_world_pbr_parallax

"%cl%" -S frag -V -o "%tmpf%" gen_frag.tmpl -DUSE_CLX_IDENT -DUSE_TX1 -DUSE_WORLD_PARALLAX -DUSE_FOG -DUSE_WORLD_BAKED_PBR -DWORLD_BAKED_PBR_SET=5
"%bh%" "%tmpf%" %outf% frag_world_pbr_parallax_fog

"%cl%" -S frag -V -o "%tmpf%" gen_frag.tmpl -DUSE_CLX_IDENT -DUSE_TX1 -DUSE_WORLD_PARALLAX -DUSE_WORLD_PARALLAX_AO -DUSE_WORLD_BAKED_PBR -DWORLD_BAKED_PBR_SET=6
"%bh%" "%tmpf%" %outf% frag_world_pbr_parallax_ao

"%cl%" -S frag -V -o "%tmpf%" gen_frag.tmpl -DUSE_CLX_IDENT -DUSE_TX1 -DUSE_WORLD_PARALLAX -DUSE_WORLD_PARALLAX_AO -DUSE_FOG -DUSE_WORLD_BAKED_PBR -DWORLD_BAKED_PBR_SET=6
"%bh%" "%tmpf%" %outf% frag_world_pbr_parallax_ao_fog

"%cl%" -S frag -V -o "%tmpf%" gen_frag.tmpl -DUSE_CLX_IDENT -DUSE_TX1 -DUSE_WORLD_PARALLAX -DUSE_WORLD_BAKED_DIRECTION -DUSE_WORLD_BAKED_PBR -DWORLD_BAKED_PBR_SET=6
"%bh%" "%tmpf%" %outf% frag_world_pbr_direction

"%cl%" -S frag -V -o "%tmpf%" gen_frag.tmpl -DUSE_CLX_IDENT -DUSE_TX1 -DUSE_WORLD_PARALLAX -DUSE_WORLD_BAKED_DIRECTION -DUSE_FOG -DUSE_WORLD_BAKED_PBR -DWORLD_BAKED_PBR_SET=6
"%bh%" "%tmpf%" %outf% frag_world_pbr_direction_fog

"%cl%" -S frag -V -o "%tmpf%" gen_frag.tmpl -DUSE_CLX_IDENT -DUSE_TX1 -DUSE_WORLD_PARALLAX -DUSE_WORLD_BAKED_DIRECTION -DUSE_WORLD_BAKED_DIRECTION_AO -DUSE_WORLD_BAKED_PBR -DWORLD_BAKED_PBR_SET=7
"%bh%" "%tmpf%" %outf% frag_world_pbr_direction_ao

"%cl%" -S frag -V -o "%tmpf%" gen_frag.tmpl -DUSE_CLX_IDENT -DUSE_TX1 -DUSE_WORLD_PARALLAX -DUSE_WORLD_BAKED_DIRECTION -DUSE_WORLD_BAKED_DIRECTION_AO -DUSE_FOG -DUSE_WORLD_BAKED_PBR -DWORLD_BAKED_PBR_SET=7
"%bh%" "%tmpf%" %outf% frag_world_pbr_direction_ao_fog

"%cl%" -S frag -V -o "%tmpf%" gen_frag.tmpl -DUSE_CLX_IDENT -DUSE_TX1 -DUSE_WORLD_BAKED_PBR -DWORLD_BAKED_F0_SET=5
"%bh%" "%tmpf%" %outf% frag_world_baked_pbr_specular

"%cl%" -S frag -V -o "%tmpf%" gen_frag.tmpl -DUSE_CLX_IDENT -DUSE_TX1 -DUSE_WORLD_BAKED_PBR -DUSE_FOG -DWORLD_BAKED_F0_SET=5
"%bh%" "%tmpf%" %outf% frag_world_baked_pbr_fog_specular

"%cl%" -S frag -V -o "%tmpf%" gen_frag.tmpl -DUSE_TX2 -DUSE_WORLD_BAKED_PBR -DWORLD_BAKED_PBR_SET=5 -DWORLD_BAKED_F0_SET=6
"%bh%" "%tmpf%" %outf% frag_world_pbr_ao_specular

"%cl%" -S frag -V -o "%tmpf%" gen_frag.tmpl -DUSE_TX2 -DUSE_FOG -DUSE_WORLD_BAKED_PBR -DWORLD_BAKED_PBR_SET=5 -DWORLD_BAKED_F0_SET=6
"%bh%" "%tmpf%" %outf% frag_world_pbr_ao_fog_specular

"%cl%" -S frag -V -o "%tmpf%" gen_frag.tmpl -DUSE_CLX_IDENT -DUSE_TX1 -DUSE_WORLD_PARALLAX -DUSE_WORLD_BAKED_PBR -DWORLD_BAKED_PBR_SET=5 -DWORLD_BAKED_F0_SET=6
"%bh%" "%tmpf%" %outf% frag_world_pbr_parallax_specular

"%cl%" -S frag -V -o "%tmpf%" gen_frag.tmpl -DUSE_CLX_IDENT -DUSE_TX1 -DUSE_WORLD_PARALLAX -DUSE_FOG -DUSE_WORLD_BAKED_PBR -DWORLD_BAKED_PBR_SET=5 -DWORLD_BAKED_F0_SET=6
"%bh%" "%tmpf%" %outf% frag_world_pbr_parallax_fog_specular

"%cl%" -S frag -V -o "%tmpf%" gen_frag.tmpl -DUSE_CLX_IDENT -DUSE_TX1 -DUSE_WORLD_PARALLAX -DUSE_WORLD_PARALLAX_AO -DUSE_WORLD_BAKED_PBR -DWORLD_BAKED_PBR_SET=6 -DWORLD_BAKED_F0_SET=7
"%bh%" "%tmpf%" %outf% frag_world_pbr_parallax_ao_specular

"%cl%" -S frag -V -o "%tmpf%" gen_frag.tmpl -DUSE_CLX_IDENT -DUSE_TX1 -DUSE_WORLD_PARALLAX -DUSE_WORLD_PARALLAX_AO -DUSE_FOG -DUSE_WORLD_BAKED_PBR -DWORLD_BAKED_PBR_SET=6 -DWORLD_BAKED_F0_SET=7
"%bh%" "%tmpf%" %outf% frag_world_pbr_parallax_ao_fog_specular

"%cl%" -S frag -V -o "%tmpf%" gen_frag.tmpl -DUSE_CLX_IDENT -DUSE_TX1 -DUSE_WORLD_PARALLAX -DUSE_WORLD_BAKED_DIRECTION -DUSE_WORLD_BAKED_PBR -DWORLD_BAKED_PBR_SET=6 -DWORLD_BAKED_F0_SET=7
"%bh%" "%tmpf%" %outf% frag_world_pbr_direction_specular

"%cl%" -S frag -V -o "%tmpf%" gen_frag.tmpl -DUSE_CLX_IDENT -DUSE_TX1 -DUSE_WORLD_PARALLAX -DUSE_WORLD_BAKED_DIRECTION -DUSE_FOG -DUSE_WORLD_BAKED_PBR -DWORLD_BAKED_PBR_SET=6 -DWORLD_BAKED_F0_SET=7
"%bh%" "%tmpf%" %outf% frag_world_pbr_direction_fog_specular

"%cl%" -S frag -V -o "%tmpf%" gen_frag.tmpl -DUSE_CLX_IDENT -DUSE_TX1 -DUSE_WORLD_PARALLAX -DUSE_WORLD_BAKED_DIRECTION -DUSE_WORLD_BAKED_DIRECTION_AO -DUSE_WORLD_BAKED_PBR -DWORLD_BAKED_PBR_SET=7 -DWORLD_BAKED_F0_SET=8
"%bh%" "%tmpf%" %outf% frag_world_pbr_direction_ao_specular

"%cl%" -S frag -V -o "%tmpf%" gen_frag.tmpl -DUSE_CLX_IDENT -DUSE_TX1 -DUSE_WORLD_PARALLAX -DUSE_WORLD_BAKED_DIRECTION -DUSE_WORLD_BAKED_DIRECTION_AO -DUSE_FOG -DUSE_WORLD_BAKED_PBR -DWORLD_BAKED_PBR_SET=7 -DWORLD_BAKED_F0_SET=8
"%bh%" "%tmpf%" %outf% frag_world_pbr_direction_ao_fog_specular

@rem double-texture fragment, fixed (rgb+a) colors

"%cl%" -S frag -V -o "%tmpf%" gen_frag.tmpl -DUSE_FIXED_COLOR -DUSE_TX1
"%bh%" "%tmpf%" %outf% frag_tx1_fixed

"%cl%" -S frag -V -o "%tmpf%" gen_frag.tmpl -DUSE_FIXED_COLOR -DUSE_TX1 -DUSE_FOG
"%bh%" "%tmpf%" %outf% frag_tx1_fixed_fog

@rem double-texture fragment, entity colors

@rem "%cl%" -S frag -V -o "%tmpf%" gen_frag.tmpl -DUSE_ENT_COLOR -DUSE_TX1
@rem "%bh%" "%tmpf%" %outf% frag_tx1_ent

@rem "%cl%" -S frag -V -o "%tmpf%" gen_frag.tmpl -DUSE_ENT_COLOR -DUSE_TX1 -DUSE_FOG
@rem "%bh%" "%tmpf%" %outf% frag_tx1_ent_fog

@rem double-texture fragment, non-identical colors

"%cl%" -S frag -V -o "%tmpf%" gen_frag.tmpl -DUSE_CL1 -DUSE_TX1
"%bh%" "%tmpf%" %outf% frag_tx1_cl

"%cl%" -S frag -V -o "%tmpf%" gen_frag.tmpl -DUSE_CL1 -DUSE_TX1 -DUSE_FOG
"%bh%" "%tmpf%" %outf% frag_tx1_cl_fog

@rem triple-texture fragment

"%cl%" -S frag -V -o "%tmpf%" gen_frag.tmpl -DUSE_TX2
"%bh%" "%tmpf%" %outf% frag_tx2

"%cl%" -S frag -V -o "%tmpf%" gen_frag.tmpl -DUSE_TX2 -DUSE_FOG
"%bh%" "%tmpf%" %outf% frag_tx2_fog

@rem triple-texture fragment, non-identical colors

"%cl%" -S frag -V -o "%tmpf%" gen_frag.tmpl -DUSE_CL2 -DUSE_TX2
"%bh%" "%tmpf%" %outf% frag_tx2_cl

"%cl%" -S frag -V -o "%tmpf%" gen_frag.tmpl -DUSE_CL2 -DUSE_TX2 -DUSE_FOG
"%bh%" "%tmpf%" %outf% frag_tx2_cl_fog

del /Q "%tmpf%"
