#!/usr/bin/env bash
set -euo pipefail

# Complete reproducible experiment runner for all Basic (B01-B10) & Optional (A1-A5, B1-B8)
# tasks plus high-SPP Barcelona Pavilion final showcase renders.

BIN="./build/pavilion_pt"
THREADS="${THREADS:-192}"

mkdir -p results/basic results/opt_a results/opt_b results/pavilion results/comparisons results/verify

echo "=================================================================="
echo " 1) AUTOMATED MATHEMATICAL VERIFICATIONS (BVH, Volume, Furnace)"
echo "=================================================================="
$BIN --verify-furnace --verify-volume | tee results/verify/volume_and_furnace.txt
$BIN --verify-bvh --scene basic_materials --bvh-rays 50000 | tee results/verify/bvh_basic.txt
$BIN --verify-bvh --scene pavilion_day --bvh-rays 300000 | tee results/verify/bvh_pavilion.txt

echo "=================================================================="
echo " 2) BASIC TASKS (B01 - B10) VALIDATION RENDERS"
echo "=================================================================="
# B01 + B02: Core Path Tracer, Diffuse, Mirror, Dielectric Glass
$BIN --scene basic_materials --width 960 --height 540 --spp 256 --threads "$THREADS" \
     --out results/basic/b01_b02_materials

# B01: Russian Roulette Unbiasedness & Speedup (RR OFF vs RR ON on Cornell Box)
$BIN --scene cornell_lights --light-mode large_area --width 640 --height 480 --spp 512 \
     --max-depth 12 --no-rr --seed 101 --save-pfm --threads "$THREADS" \
     --out results/basic/b01_rr_off | tee results/verify/b01_rr_off.txt
$BIN --scene cornell_lights --light-mode large_area --width 640 --height 480 --spp 512 \
     --max-depth 12 --rr-start 3 --seed 202 --save-pfm --threads "$THREADS" \
     --out results/basic/b01_rr_on | tee results/verify/b01_rr_on.txt

# B05: Mapped Color Textures & Custom Procedural Barcelona Travertine
$BIN --scene procedural_texture --width 960 --height 540 --spp 256 --threads "$THREADS" \
     --out results/basic/b05_procedural_travertine

# B06: Point Light vs Small Area Light vs Large Area Light
$BIN --scene cornell_lights --light-mode point --width 640 --height 480 --spp 256 --threads "$THREADS" \
     --out results/basic/b06_point_light
$BIN --scene cornell_lights --light-mode small_area --width 640 --height 480 --spp 256 --threads "$THREADS" \
     --out results/basic/b06_small_area
$BIN --scene cornell_lights --light-mode large_area --width 640 --height 480 --spp 256 --threads "$THREADS" \
     --out results/basic/b06_large_area

# B07: Anti-Aliasing (1 spp center vs Jittered vs Halton Gaussian vs Halton Mitchell)
$BIN --scene anti_aliasing --aa none --filter box --width 800 --height 480 --spp 1 --threads "$THREADS" \
     --out results/basic/b07_aa_none_1spp
$BIN --scene anti_aliasing --aa jitter --filter box --width 800 --height 480 --spp 16 --threads "$THREADS" \
     --out results/basic/b07_aa_jitter_16spp
$BIN --scene anti_aliasing --aa halton --filter gaussian --width 800 --height 480 --spp 64 --threads "$THREADS" \
     --out results/basic/b07_aa_halton_64spp
$BIN --scene anti_aliasing --aa halton --filter mitchell --width 800 --height 480 --spp 64 --threads "$THREADS" \
     --out results/basic/b07_aa_mitchell_64spp

# B08: Thin-Lens Depth of Field (Pinhole vs Near / Mid / Far focus)
$BIN --scene depth_of_field --enable-dof 0 --width 800 --height 480 --spp 128 --threads "$THREADS" \
     --out results/basic/b08_dof_pinhole
$BIN --scene depth_of_field --enable-dof 1 --lens-radius 0.16 --focal-dist 4.2 --width 800 --height 480 --spp 192 --threads "$THREADS" \
     --out results/basic/b08_dof_near
$BIN --scene depth_of_field --enable-dof 1 --lens-radius 0.16 --focal-dist 6.2 --width 800 --height 480 --spp 192 --threads "$THREADS" \
     --out results/basic/b08_dof_mid
$BIN --scene depth_of_field --enable-dof 1 --lens-radius 0.18 --focal-dist 8.4 --width 800 --height 480 --spp 192 --threads "$THREADS" \
     --out results/basic/b08_dof_far

# B09: Motion Blur OFF vs ON
$BIN --scene motion_blur --enable-motion-blur 0 --width 800 --height 450 --spp 192 --threads "$THREADS" \
     --out results/basic/b09_motion_off
$BIN --scene motion_blur --enable-motion-blur 1 --width 800 --height 450 --spp 256 --threads "$THREADS" \
     --out results/basic/b09_motion_on

# B10: Alpha-Masked Geometry & Consistent Alpha Shadows OFF vs ON
$BIN --scene alpha_shadow --enable-alpha 0 --width 800 --height 450 --spp 192 --threads "$THREADS" \
     --out results/basic/b10_alpha_off
$BIN --scene alpha_shadow --enable-alpha 1 --width 800 --height 450 --spp 192 --threads "$THREADS" \
     --out results/basic/b10_alpha_on

echo "=================================================================="
echo " 3) OPTIONAL TASKS A (GUANCHENG DU: A1 - A5)"
echo "=================================================================="
# A1: Full Barcelona Pavilion end-to-end render timing Median vs SAH BVH (64 spp @ 960x510)
$BIN --scene pavilion_day --bvh median --width 960 --height 510 --spp 32 --threads "$THREADS" \
     --out results/opt_a/a1_pavilion_median | tee results/verify/a1_render_median.txt
$BIN --scene pavilion_day --bvh sah --width 960 --height 510 --spp 32 --threads "$THREADS" \
     --out results/opt_a/a1_pavilion_sah | tee results/verify/a1_render_sah.txt

# A2: HDR Environment Lighting (Uniform vs Importance, Octahedral & LatLong, RMSE vs 1024 spp Ref)
$BIN --scene hdr_envmap --env-proj octahedral --env-sampling importance --width 640 --height 360 --spp 1024 \
     --seed 9001 --save-pfm --threads "$THREADS" --out results/opt_a/a2_hdr_ref
for spp in 16 64 256; do
  $BIN --scene hdr_envmap --env-proj octahedral --env-sampling uniform --width 640 --height 360 --spp "$spp" \
       --seed 11 --save-pfm --threads "$THREADS" --out "results/opt_a/a2_hdr_uniform_${spp}"
  $BIN --scene hdr_envmap --env-proj octahedral --env-sampling importance --width 640 --height 360 --spp "$spp" \
       --seed 22 --save-pfm --threads "$THREADS" --out "results/opt_a/a2_hdr_imp_${spp}"
done
$BIN --scene hdr_envmap --env-proj latlong --env-sampling uniform --width 640 --height 360 --spp 64 \
     --seed 33 --save-pfm --threads "$THREADS" --out results/opt_a/a2_hdr_latlong_uniform_64
$BIN --scene hdr_envmap --env-proj latlong --env-sampling importance --width 640 --height 360 --spp 64 \
     --seed 44 --save-pfm --threads "$THREADS" --out results/opt_a/a2_hdr_latlong_imp_64

# A3: Veach MIS Benchmark (BSDF vs NEE vs MIS Balance vs MIS Power — Equal SPP=32 & Equal Time)
$BIN --scene veach_mis --integrator mis --mis-heuristic power --width 800 --height 600 --spp 2048 \
     --max-depth 4 --seed 999 --save-pfm --threads "$THREADS" --out results/opt_a/a3_veach_ref
$BIN --scene veach_mis --integrator bsdf --width 800 --height 600 --spp 32 --max-depth 4 --seed 10 \
     --save-pfm --threads "$THREADS" --out results/opt_a/a3_veach_bsdf_32 | tee results/verify/a3_bsdf32.txt
$BIN --scene veach_mis --integrator nee --width 800 --height 600 --spp 32 --max-depth 4 --seed 20 \
     --save-pfm --threads "$THREADS" --out results/opt_a/a3_veach_nee_32 | tee results/verify/a3_nee32.txt
$BIN --scene veach_mis --integrator mis --mis-heuristic balance --width 800 --height 600 --spp 32 --max-depth 4 --seed 30 \
     --save-pfm --threads "$THREADS" --out results/opt_a/a3_veach_mis_balance_32 | tee results/verify/a3_misbal32.txt
$BIN --scene veach_mis --integrator mis --mis-heuristic power --width 800 --height 600 --spp 32 --max-depth 4 --seed 40 \
     --save-pfm --threads "$THREADS" --out results/opt_a/a3_veach_mis_power_32 | tee results/verify/a3_mispwr32.txt

# Equal-time Veach MIS (BSDF gets 2x SPP = 64 vs NEE=48 vs MIS=32 to compensate for NEE shadow ray cost)
$BIN --scene veach_mis --integrator bsdf --width 800 --height 600 --spp 64 --max-depth 4 --seed 110 \
     --save-pfm --threads "$THREADS" --out results/opt_a/a3_veach_bsdf_eqtime | tee results/verify/a3_bsdf_eqt.txt
$BIN --scene veach_mis --integrator nee --width 800 --height 600 --spp 48 --max-depth 4 --seed 120 \
     --save-pfm --threads "$THREADS" --out results/opt_a/a3_veach_nee_eqtime | tee results/verify/a3_nee_eqt.txt
$BIN --scene veach_mis --integrator mis --mis-heuristic power --width 800 --height 600 --spp 32 --max-depth 4 --seed 130 \
     --save-pfm --threads "$THREADS" --out results/opt_a/a3_veach_mis_power_eqtime | tee results/verify/a3_mis_eqt.txt

# A4: Adaptive Mipmap (Point vs Bilinear vs Trilinear vs EWA @ 1 spp + Level Vis + 256 spp GT)
$BIN --scene mipmap_plane --tex-filter bilinear --aa halton --width 800 --height 500 --spp 256 \
     --save-pfm --threads "$THREADS" --out results/opt_a/a4_mip_gt
$BIN --scene mipmap_plane --tex-filter point --aa none --filter box --width 800 --height 500 --spp 1 \
     --save-pfm --threads "$THREADS" --out results/opt_a/a4_mip_point_1spp
$BIN --scene mipmap_plane --tex-filter bilinear --aa none --filter box --width 800 --height 500 --spp 1 \
     --save-pfm --threads "$THREADS" --out results/opt_a/a4_mip_bilinear_1spp
$BIN --scene mipmap_plane --tex-filter trilinear --aa none --filter box --width 800 --height 500 --spp 1 \
     --save-pfm --threads "$THREADS" --out results/opt_a/a4_mip_trilinear_1spp
$BIN --scene mipmap_plane --tex-filter ewa --aa none --filter box --width 800 --height 500 --spp 1 \
     --save-pfm --threads "$THREADS" --out results/opt_a/a4_mip_ewa_1spp
$BIN --scene mipmap_plane --tex-filter ewa --visualize-mipmap --aa none --filter box --width 800 --height 500 --spp 1 \
     --threads "$THREADS" --out results/opt_a/a4_mip_levels

# A5: Chromatic Dispersion (OFF vs ON — Cauchy Prism + Schott SF11 + Sellmeier Diamond)
$BIN --scene dispersion_prism --enable-dispersion 0 --width 960 --height 540 --spp 384 --max-depth 12 \
     --threads "$THREADS" --out results/opt_a/a5_dispersion_off
$BIN --scene dispersion_prism --enable-dispersion 1 --width 960 --height 540 --spp 512 --max-depth 12 \
     --threads "$THREADS" --out results/opt_a/a5_dispersion_on

echo "=================================================================="
echo " 4) OPTIONAL TASKS B (SHUAIZE LIU: B1 - B7)"
echo "=================================================================="
# B1: Principled BSDF 5x5 Roughness x Metallic Grid
$BIN --scene principled_grid --width 800 --height 800 --spp 256 --threads "$THREADS" \
     --out results/opt_b/b1_principled_grid

# B2: Multi-Layer BSDF (Uncoated vs Clear-Coated vs Absorbing Glaze vs Coated Copper)
$BIN --scene layered_compare --width 960 --height 540 --spp 320 --threads "$THREADS" \
     --out results/opt_b/b2_layered_compare

# B3: Normal Mapping OFF vs ON
$BIN --scene normal_map_test --enable-normal-map 0 --width 800 --height 450 --spp 256 --threads "$THREADS" \
     --out results/opt_b/b3_normal_off
$BIN --scene normal_map_test --enable-normal-map 1 --normal-strength 1.0 --width 800 --height 450 --spp 256 --threads "$THREADS" \
     --out results/opt_b/b3_normal_on

# B4: Height / Bump Mapping OFF vs ON vs Strong
$BIN --scene bump_map_test --enable-bump-map 0 --width 800 --height 450 --spp 256 --threads "$THREADS" \
     --out results/opt_b/b4_bump_off
$BIN --scene bump_map_test --enable-bump-map 1 --bump-scale 0.035 --width 800 --height 450 --spp 256 --threads "$THREADS" \
     --out results/opt_b/b4_bump_on
$BIN --scene bump_map_test --enable-bump-map 1 --bump-scale 0.075 --width 800 --height 450 --spp 256 --threads "$THREADS" \
     --out results/opt_b/b4_bump_strong

# B5: Homogeneous Volume (OFF vs Isotropic vs Forward HG vs Backward HG)
$BIN --scene volume_homo --enable-volumes 0 --width 800 --height 450 --spp 192 --threads "$THREADS" \
     --out results/opt_b/b5_vol_off
$BIN --scene volume_homo --enable-volumes 1 --vol-g 0.0 --width 800 --height 450 --spp 320 --threads "$THREADS" \
     --out results/opt_b/b5_vol_iso
$BIN --scene volume_homo --enable-volumes 1 --vol-g 0.65 --width 800 --height 450 --spp 320 --threads "$THREADS" \
     --out results/opt_b/b5_vol_fwd
$BIN --scene volume_homo --enable-volumes 1 --vol-g -0.50 --width 800 --height 450 --spp 320 --threads "$THREADS" \
     --out results/opt_b/b5_vol_back

# B6: Inhomogeneous Volume (Homogeneous ref vs ExpHeightFog vs 3D Turbulent Cloud)
$BIN --scene volume_inhomo --vol-field homo --width 720 --height 500 --spp 256 --threads "$THREADS" \
     --out results/opt_b/b6_vol_homo_ref
$BIN --scene volume_inhomo --vol-field exp --width 720 --height 500 --spp 256 --threads "$THREADS" \
     --out results/opt_b/b6_vol_exp_fog
$BIN --scene volume_inhomo --vol-field cloud --width 720 --height 500 --spp 320 --threads "$THREADS" \
     --out results/opt_b/b6_vol_cloud

# B7: Volumetric Emission (Surface Reference vs Self-Luminous Blackbody Volume Plume)
$BIN --scene volume_emission --vol-field surface_ref --width 720 --height 500 --spp 320 --threads "$THREADS" \
     --out results/opt_b/b7_vol_surface_ref
$BIN --scene volume_emission --vol-field plume --width 720 --height 500 --spp 384 --clamp 15 --threads "$THREADS" \
     --out results/opt_b/b7_vol_emission

echo "=================================================================="
echo " 5) FINAL BARCELONA PAVILION HERO & CLOSE-UP RENDERS (B03, B8)"
echo "=================================================================="
# Hero 1: Full-Resolution Barcelona Pavilion Daylight (1600x850 @ 1024 spp!)
$BIN --scene pavilion_day --width 1600 --height 850 --spp 1024 --max-depth 10 --rr-start 5 \
     --regularize --indirect-clamp 2.5 --clamp 25 --denoise --denoise-passes 3 --denoise-phi 2.2 \
     --threads "$THREADS" --out results/pavilion/pavilion_day | tee results/verify/pavilion_day.txt

# Hero 2: Custom Golden-Hour Barcelona Pavilion (1600x850 @ 1024 spp!)
$BIN --scene pavilion_warm --width 1600 --height 850 --spp 1024 --max-depth 10 --rr-start 5 \
     --regularize --indirect-clamp 2.5 --clamp 25 --denoise --denoise-passes 3 --denoise-phi 2.2 \
     --threads "$THREADS" --out results/pavilion/pavilion_warm | tee results/verify/pavilion_warm.txt

# Hero 3: Barcelona Pavilion Night with Blackbody Area Lights & Lanterns (1600x850 @ 1024 spp!)
$BIN --scene pavilion_night --width 1600 --height 850 --spp 1024 --max-depth 10 --rr-start 5 \
     --regularize --indirect-clamp 1.0 --clamp 20 --denoise --denoise-passes 3 --denoise-phi 3.0 \
     --threads "$THREADS" --out results/pavilion/pavilion_night | tee results/verify/pavilion_night.txt

# Hero 4: Morning Courtyard Mist over Barcelona Pavilion (1280x680 @ 512 spp!)
$BIN --scene pavilion_mist --width 1280 --height 680 --spp 512 --max-depth 10 --rr-start 5 \
     --regularize --indirect-clamp 2.5 --clamp 20 --denoise --denoise-passes 3 --denoise-phi 2.5 \
     --threads "$THREADS" --out results/pavilion/pavilion_mist | tee results/verify/pavilion_mist.txt

# Material Close-Ups (960x600 @ 512 spp!)
$BIN --scene pavilion_closeup_pool --width 960 --height 600 --spp 512 --max-depth 10 --rr-start 5 \
     --regularize --indirect-clamp 2.5 --clamp 25 --denoise --denoise-passes 3 --denoise-phi 2.2 \
     --threads "$THREADS" --out results/pavilion/pavilion_closeup_pool
$BIN --scene pavilion_closeup_marble --width 960 --height 600 --spp 512 --max-depth 10 --rr-start 5 \
     --regularize --indirect-clamp 2.5 --clamp 25 --denoise --denoise-passes 3 --denoise-phi 2.4 \
     --threads "$THREADS" --out results/pavilion/pavilion_closeup_marble
$BIN --scene pavilion_closeup_travertine --width 960 --height 600 --spp 512 --max-depth 10 --rr-start 5 \
     --regularize --indirect-clamp 2.5 --clamp 25 --denoise --denoise-passes 3 --denoise-phi 2.2 \
     --threads "$THREADS" --out results/pavilion/pavilion_closeup_travertine
$BIN --scene pavilion_closeup_travertine --procedural-travertine --width 960 --height 600 --spp 512 --max-depth 10 --rr-start 5 \
     --regularize --indirect-clamp 2.5 --clamp 25 --denoise --denoise-passes 3 --denoise-phi 2.2 \
     --threads "$THREADS" --out results/pavilion/pavilion_closeup_travertine_proc

echo "=================================================================="
echo " 6) QUANTITATIVE METRICS, COMPARISON STRIPS & PNG OPTIMIZATION"
echo "=================================================================="
python3 scripts/analyze_metrics.py

# Remove temporary raw linear .pfm files after metrics extraction so git stays sleek
find results/ -name '*.pfm' -delete
echo "ALL EXPERIMENTS COMPLETE!"
