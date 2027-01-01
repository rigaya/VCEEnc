# VCEEnc Release Notes

## 9.27

- Speed up [--vpp-kfm](./VCEEncC_Options.en.md#--vpp-kfm-param1value1param2value2), [--vpp-rtgmc](./VCEEncC_Options.en.md#--vpp-rtgmc-param1value1), [--vpp-degrain](./VCEEncC_Options.en.md#--vpp-degrain-param1value1), and [--vpp-nnedi](./VCEEncC_Options.en.md#--vpp-nnedi-param1value1param2value2).
- Speed up encoding by prefetching OpenCL input and submitting surfaces to AMF asynchronously.
- Speed up OpenCL Spline, Lanczos, and Gauss resize. ([--vpp-resize](./VCEEncC_Options.en.md#--vpp-resize-string))
- Fix combing remaining in [--vpp-kfm](./VCEEncC_Options.en.md#--vpp-kfm-param1value1param2value2) 60p output due to a still-frame detection mismatch.
- Fix KFM AMD analysis dropping the last 16 Wave32 lanes from the reduction. ([--vpp-kfm](./VCEEncC_Options.en.md#--vpp-kfm-param1value1param2value2))
- Fix NNEDI candidate counting leaving the last Wave32 pixels unprocessed on Radeon. ([--vpp-nnedi](./VCEEncC_Options.en.md#--vpp-nnedi-param1value1param2value2))
- Fix [--vpp-stab](./VCEEncC_Options.en.md#--vpp-stab-param1value1param2value2) correction direction and scene-cut detection, and run motion estimation through correction on the GPU. ( QSVEnc#357 )
- Round OpenCL output to the specified bit depth, and match luma and chroma rounding in P010 raw output. ([--output-depth](./VCEEncC_Options.en.md#--output-depth-int)) ( QSVEnc#358 )
- Fix audio or subtitles being dropped on short videos when the output thread is delayed. ( QSVEnc#360 ) by @teaching-droid
- Reflect mux failures during shutdown in the exit code. ( QSVEnc#360 )
- Fix HDR10+ metadata being lost or shifted with denoise, frame drop, deinterlace, IVTC, and KFM. ([--dhdr10-info copy](./VCEEncC_Options.en.md#--dhdr10-info-copy-hevc-av1)) ( QSVEnc#352 )
- Support multiple HEVC SEI messages and temporal layers, and copy HDR10+ separately from captions. ([--dhdr10-info copy](./VCEEncC_Options.en.md#--dhdr10-info-copy-hevc-av1)) ( QSVEnc#353 ) by @teaching-droid
- Recognize HDR10+ version 0 on AV1 input/output, and prevent double T.35 headers. ([--dhdr10-info copy](./VCEEncC_Options.en.md#--dhdr10-info-copy-hevc-av1)) ( QSVEnc#353 ) by @teaching-droid
- Limit OpenCL plane copy to the cropped region, preventing writes into the next line. ([--crop](./VCEEncC_Options.en.md#--crop-intintintint)) ( QSVEnc#350 )
- Fix color conversion at the end of each line and rounding. ( QSVEnc#351 )
- Fix OpenCL Lanczos downscale losing the center pixel weight. ([--vpp-resize](./VCEEncC_Options.en.md#--vpp-resize-string))
- Keep NV12 and P010 UV pitch for raw and shared-memory input. ([--raw](./VCEEncC_Options.en.md#--raw))
- Detect AMF initialization exceptions and output stalls, and treat a container with no video as an error.
- Search the AMF runtime from the driver locations of the target GPU.
- On Linux, load libvsscript.so when the traditional VapourSynth library name is missing. ([--vpy](./VCEEncC_Options.en.md#--vpy))
- Fix a prefetch surface race and detect stalls while waiting for the AMF input queue.

## 9.26

- Add [--vpp-mosquitonr](./VCEEncC_Options.en.md#--vpp-mosquitonr-param1value1param2value2) to reduce mosquito noise around edges.
- Optimize [--vpp-kfm](./VCEEncC_Options.en.md#--vpp-kfm-param1value1param2value2), [--vpp-rtgmc](./VCEEncC_Options.en.md#--vpp-rtgmc-param1value1), [--vpp-degrain](./VCEEncC_Options.en.md#--vpp-degrain-param1value1), [--vpp-nnedi](./VCEEncC_Options.en.md#--vpp-nnedi-param1value1param2value2), and [--vpp-bm3d](./VCEEncC_Options.en.md#--vpp-bm3d-param1value1param2value2).
- Optimize [--vpp-nnedi](./VCEEncC_Options.en.md#--vpp-nnedi-param1value1param2value2) prediction on RDNA 3/4 with WMMA.
- Fix asymmetric interpolation weights in OpenCL bilinear downscale. ([--vpp-resize](./VCEEncC_Options.en.md#--vpp-resize-string))
- Fix OpenCL resize truncating instead of rounding, which prevented Jinc from outputting the maximum value. ([--vpp-resize](./VCEEncC_Options.en.md#--vpp-resize-string)) ( QSVEnc#356 )
- Limit the timestamp check for HDR10+ copy to [--avhw](./VCEEncC_Options.en.md#--avhw). ([--dhdr10-info copy](./VCEEncC_Options.en.md#--dhdr10-info-copy-hevc-av1))
- Fix [--vpp-bm3d](./VCEEncC_Options.en.md#--vpp-bm3d-param1value1param2value2) rejecting 16-bit internal format. ( QSVEnc#355 )
- Fix a crash when [--data-copy](./VCEEncC_Options.en.md#--data-copy-intstringintstring) is used with an input that has a tmcd track. ( NVEnc#829 )
- Fix overflow of near-maximum values when converting from 16-bit to a lower bit depth.
- Fix [--vpp-kfm](./VCEEncC_Options.en.md#--vpp-kfm-param1value1param2value2) VFR tail and shutdown handling.
- Fix OpenCL copy races and crop-region handling.

## 9.25

- Add [--dynamic-rc](./VCEEncC_Options.en.md#--dynamic-rc-rangeparamvalue) to change rate control parameters in a range of input frames or presentation timestamps.
- Add [--vpp-autolevels](./VCEEncC_Options.en.md#--vpp-autolevels-param1value1param2value2) to adjust levels and gamma from luminance statistics of nearby frames.
- Add [--dhdr10-gen](./VCEEncC_Options.en.md#--dhdr10-gen-hevc-av1) to generate HDR10+ metadata from each output frame.
- Add [--video-disp-rotation](./VCEEncC_Options.en.md#--video-disp-rotation-autoclearint) to set display rotation metadata without rotating pixels.
- On VA-API H.264, avoid a hang in older Mesa when the SPS contains both color description and [--sar](./VCEEncC_Options.en.md#--sar-intint), by applying those fields with a bitstream filter instead of the encoder. ([--backend](./VCEEncC_Options.en.md#--backend-autoamfvaapi-linux))
- Fix HDR10+ metadata being attached to the previous access unit when [--aud](./VCEEncC_Options.en.md#--aud) is enabled.
- Fix [--vpp-fft3d](./VCEEncC_Options.en.md#--vpp-fft3d-param1value1param2value2) allocating a taller temporary buffer than the filter uses.
- Fix [--vpp-fft3d](./VCEEncC_Options.en.md#--vpp-fft3d-param1value1param2value2) output clamp exceeding the maximum pixel value.
- Fix [--trim](./VCEEncC_Options.en.md#--trim-intintintintintint) start on software decode when B-frames precede the first keyframe.
- Fix [--audio-copy](./VCEEncC_Options.en.md#--audio-copy-intstringintstring) of PCM with an unspecified channel layout failing when writing MP4/MOV.

## 9.24

- Add `hdr2sdr=bt2446a` and `bt2446a-preview` to [--vpp-colorspace](./VCEEncC_Options.en.md#--vpp-colorspace-param1value1param2value2).
- Speed up [--vpp-kfm](./VCEEncC_Options.en.md#--vpp-kfm-param1value1param2value2).
- Speed up [--vpp-afs](./VCEEncC_Options.en.md#--vpp-afs-param1value1param2value2).
- Fix minor issues in [--vpp-afs](./VCEEncC_Options.en.md#--vpp-afs-param1value1param2value2).
- Fix [--parallel](./VCEEncC_Options.en.md#--parallel-int-or-string) with [--vpp-afs](./VCEEncC_Options.en.md#--vpp-afs-param1value1param2value2) and [--tcfile-in](./VCEEncC_Options.en.md#--tcfile-in-string) applying the 1/4 timebase twice, which made the video 4x as long.
- Fix a race when [--audio-filter](./VCEEncC_Options.en.md#--audio-filter-intstringstring) is reinitialized while the encode thread is still using it.
- Support libplacebo API 387.
- Update the FFmpeg libraries to 9.1.

## 9.23

- Add VPP filter preview. ( With [HWEncVppPreview](https://github.com/rigaya/HWEncVppPreview) )
- Add [--seek](./QSVEncC_Options.en.md#--seek-intintintint) support for avi/avs/vpy input.
- Speed up y4m/raw output writes.
- Accept `auto` for `--vpp-onnx-cache-dir`, matching the documented default cache location.
- Fix [--vpp-colorspace](./VCEEncC_Options.en.md#--vpp-colorspace-param1value1param2value2) failing with no path when range and matrix (or similar) change in the same stage.
- [--vpp-colorspace](./VCEEncC_Options.en.md#--vpp-colorspace-param1value1param2value2) inherits unspecified parameters from the input or the previous stage, and the output VUI follows the conversion. HDR2SDR and LUT keep their default output.
- Fix a crash when multiple [--vpp-colorspace](./VCEEncC_Options.en.md#--vpp-colorspace-param1value1param2value2) conversions are chained.
- Improve timestamp output of [--vpp-afs](./VCEEncC_Options.en.md#--vpp-afs-param1value1param2value2) and [--vpp-kfm](./VCEEncC_Options.en.md#--vpp-kfm-param1value1param2value2) `mode=24`.
- Fix [--vpp-afs](./VCEEncC_Options.en.md#--vpp-afs-param1value1param2value2) timestamps drifting with [--avsync](./VCEEncC_Options.en.md#--avsync-string) `vfr` or a custom [--timebase](./VCEEncC_Options.en.md#--timebase-intint).
- Fix an abort during flush that kept queuing empty work, so the process never exited and memory use kept growing.
- Fix GPU performance counter thread force-termination running after detach, seen with [--perf-monitor](./VCEEncC_Options.en.md#--perf-monitor-stringstring). ( NVEnc#809 )

## 9.22

- Speed up [--vpp-kfm](./VCEEncC_Options.en.md#--vpp-kfm-param1value1param2value2), [--vpp-rtgmc](./VCEEncC_Options.en.md#--vpp-rtgmc-param1value1), and [--vpp-degrain](./VCEEncC_Options.en.md#--vpp-degrain-param1value1).
- Reduce memory use of [--vpp-rtgmc](./VCEEncC_Options.en.md#--vpp-rtgmc-param1value1).
- Fix [--vpp-kfm](./VCEEncC_Options.en.md#--vpp-kfm-param1value1param2value2) 24p with UCF and high bit depth stopping output.
- Fix [--vpp-kfm](./VCEEncC_Options.en.md#--vpp-kfm-param1value1param2value2) `ucf=on` VFR/24p aborting during end-of-stream handling.
- Fix [--ssim](./VCEEncC_Options.en.md#--ssim), [--psnr](./VCEEncC_Options.en.md#--psnr), and [--vmaf](./VCEEncC_Options.en.md#--vmaf-param1value1param2value2) aborting mid-encode.
- Minor fixes for [--seek](./VCEEncC_Options.en.md#--seek-intintintint) and [--seekto](./VCEEncC_Options.en.md#--seekto-intintintint).
- Fix a task error during flush dropping frames while still exiting successfully.
- Add a PAL/SECAM VHS restoration filter ([--vpp-vhs-restore](./VCEEncC_Options.en.md#--vpp-vhs-restore-param1value1param2value2)). ( HWEnc-onnx-models#1 )
- Fix error logging when IO statistics are unavailable on Linux. ( NVEnc#807 )

## 9.21

- Speed up Linux AMF encoding with OpenCL filters, by copying filter output to a host surface and submitting it on a dedicated thread.
- On Linux, map and unmap input frames on a dedicated queue so the host does not wait for queued GPU work.
- Fix [--vpp-kfm](./VCEEncC_Options.en.md#--vpp-kfm-param1value1param2value2) frame count and tail frames varying between runs on ROCm.
- Speed up [--vpp-kfm](./VCEEncC_Options.en.md#--vpp-kfm-param1value1param2value2).
- Fix [--vpp-kfm](./VCEEncC_Options.en.md#--vpp-kfm-param1value1param2value2) aborting when used with [--trim](./VCEEncC_Options.en.md#--trim-intintintintintint).
- Fix accumulated rounding error of TrueHD in [--audio-copy](./VCEEncC_Options.en.md#--audio-copy-intstringintstring). ( NVEnc#805 )
- Improve CPU usage readout on Linux.
- Fix raw output dropping frames still queued at shutdown.
- Fix [--vpp-rtgmc](./VCEEncC_Options.en.md#--vpp-rtgmc-param1value1) failing on Mesa rusticl.
- Fix [-c raw](./VCEEncC_Options.en.md#-c---codec-string) with no filters failing on VA-API.
- Fix VA-API exiting because not enough frames are allocated when an OpenCL filter such as [--vpp-kfm](./VCEEncC_Options.en.md#--vpp-kfm-param1value1param2value2) emits multiple frames per input.
- Fix [--fallback-bitdepth](./VCEEncC_Options.en.md#--fallback-bitdepth) being ignored on VA-API, so encoding failed on GPUs without 10-bit support.

## 9.20

- Fix [--vpp-afs](./VCEEncC_Options.en.md#--vpp-afs-param1value1param2value2) non deterministic behaviour.
- Fix [--vpp-afs](./VCEEncC_Options.en.md#--vpp-afs-param1value1param2value2) failing on runtimes without `cl_khr_image2d_from_buffer`, such as Mesa rusticl.
- Fix a crash during [--vpp-afs](./VCEEncC_Options.en.md#--vpp-afs-param1value1param2value2) cleanup with YUV444.
- Fix OpenCL interop failing when multiple Intel OpenCL platforms are present.

## 9.19

- Fix OpenCL not available when using VA-API in 9.18. (Linux)

## 9.18

- Add VA-API encoding on Linux ([--backend](./VCEEncC_Options.en.md#--backend-autoamfvaapi-linux)).
  - With [--backend](./VCEEncC_Options.en.md#--backend-autoamfvaapi-linux) `auto`, fall back to VA-API when AMF cannot encode the selected codec.
- Allow [--interlace](./VCEEncC_Options.en.md#--interlace-string) `auto` on Linux.
- Set `RUSTICL_ENABLE=radeonsi` when unset, so Mesa OpenCL (rusticl) can use Radeon GPUs.
- Drop AMF from Linux package dependencies, so encoding works through VA-API without AMF.
- Fix a stall on H.264 with many reference frames when using the AMF hardware decoder.
- On Linux AMF, fall back to software decoding for H.264 streams whose DPB is 16.
- Fix a freeze and an incorrect exit status when using [--ssim](./VCEEncC_Options.en.md#--ssim) or [--psnr](./VCEEncC_Options.en.md#--psnr). ( #145 )
- Fix the end-of-row write in [--vpp-tweak](./VCEEncC_Options.en.md#--vpp-tweak-param1value1param2value2). ( #144 )
- Fix [--trim](./VCEEncC_Options.en.md#--trim-intintintintintint) reading an uninitialized trim list when the input frame count is known.
- Fix pixel format conversion bugs.

## 9.17

- Add VMAF quality evaluation ([--vmaf](./VCEEncC_Options.en.md#--vmaf-param1value1param2value2)).
- Change default MPEG-2 decoding to [--avsw](./VCEEncC_Options.en.md#--avsw-string).
- Fix switching to software decoding when `rff=true`.
- Support RFF in [--vpp-kfm](./VCEEncC_Options.en.md#--vpp-kfm-param1value1param2value2) `mode=24/60`.
- Fix a race in [--vpp-afs](./VCEEncC_Options.en.md#--vpp-afs-param1value1param2value2) subgroup aggregation.
- Fix [--vpp-onnx](./VCEEncC_Options.en.md#--vpp-onnx-param1value1param2value2) `out_res` allowing non-OpenCL resizers.
- Speed up [--vpp-descale](./VCEEncC_Options.en.md#--vpp-descale-param1value1param2value2).
- Speed up [--vpp-maa](./VCEEncC_Options.en.md#--vpp-maa-param1value1param2value2).
- Speed up [--vpp-softlight](./VCEEncC_Options.en.md#--vpp-softlight-param1value1param2value2).
- Speed up [--vpp-hqdn3d](./VCEEncC_Options.en.md#--vpp-hqdn3d-param1value1param2value2).

## 9.16

- Support device selection in [--check-hw](./VCEEncC_Options.en.md#--check-hw-int).
- Speed up [--vpp-kfm](./VCEEncC_Options.en.md#--vpp-kfm-param1value1param2value2) `mode=24`.
- Fix issues with timestamp when using y4m reader.

## 9.15

- Optimize high bit depth output with [-c raw](./VCEEncC_Options.en.md#-c---codec-string).
- Fix behavior when `--disable-opencl` is used.

## 9.14

- Add VPP filters and some feature extenstion.
  - [--vpp-bm3d](./VCEEncC_Options.en.md#--vpp-bm3d-param1value1param2value2)
  - [--vpp-dehaze](./VCEEncC_Options.en.md#--vpp-dehaze-param1value1param2value2)
  - [--vpp-clahe](./VCEEncC_Options.en.md#--vpp-clahe-param1value1param2value2)
  - [--vpp-guidedfilter](./VCEEncC_Options.en.md#--vpp-guidedfilter-param1value1param2value2)
  - [--vpp-nnedi-upscale](./VCEEncC_Options.en.md#--vpp-nnedi-upscale-param1value1param2value2)
  - Add `dpid` (detail preserving downscaling) and `area` interpolation to [--vpp-resize](./VCEEncC_Options.en.md#--vpp-resize-string).
  - Add arbitrary frame-rate conversion to [--vpp-rife-ov](./VCEEncC_Options.en.md#--vpp-rife-ov-param1value1param2value2).
  - Support 10bit input in [--vpp-rife-ov](./VCEEncC_Options.en.md#--vpp-rife-ov-param1value1param2value2).
  - Add `temperature=` light-source color temperature to [--vpp-colorfix](./VCEEncC_Options.en.md#--vpp-colorfix-param1value1param2value2).
  - Add `vibrance` adjustment to [--vpp-tweak](./VCEEncC_Options.en.md#--vpp-tweak-param1value1param2value2).
  - Add vignette (peripheral light falloff) correction to [--vpp-lenscorrection](./VCEEncC_Options.en.md#--vpp-lenscorrection-param1value1param2value2).
  - Add block-boundary spacing (`grid`) to [--vpp-deblock](./VCEEncC_Options.en.md#--vpp-deblock-param1value1param2value2).
- VPP filter fixes.
  - Fix 16bit YUV conversion in [--vpp-rife-ov](./VCEEncC_Options.en.md#--vpp-rife-ov-param1value1param2value2).
  - Fix missing last frames in [--vpp-rife-ov](./VCEEncC_Options.en.md#--vpp-rife-ov-param1value1param2value2) conversion.
  - Fix missing last frames in [--vpp-ivtc](./VCEEncC_Options.en.md#--vpp-ivtc-param1value1param2value2).
  - Fix [--vpp-resize](./VCEEncC_Options.en.md#--vpp-resize-string) sub-parameter parsing on OpenCL-only builds.
- Add y4m timestamp extension and frame duration support ([--y4m-timestamp](./VCEEncC_Options.en.md#--y4m-timestamp)).
- Support track exclusion with `!` for audio/subtitle/data selection ([--audio-copy](./VCEEncC_Options.en.md#--audio-copy-intstringintstring), [--audio-codec](./VCEEncC_Options.en.md#--audio-codec-intstringstringstringstringstringstring), [--sub-copy](./VCEEncC_Options.en.md#--sub-copy-intstringintstring), [--sub-codec](./VCEEncC_Options.en.md#--sub-codec-intstringstring), [--data-copy](./VCEEncC_Options.en.md#--data-copy-intstringintstring)).
- Build OpenCL programs in parallel at initialization.
- Fix 10bit raw Y4M pipe output.
- Keep input bit depth when `--vpp-deint-csp` is `input`.

## 9.13

- Update ffmpeg libraries. -> [binaries and src](https://github.com/rigaya/ffmpeg_dlls_for_hwenc/releases/tag/20260812), [build_scripts](https://github.com/rigaya/build_scripts)
  - ffmpeg 8.0 -> 9.0.1
  - libvmaf 3.0.0 -> 3.2.0
  - libpng 1.6.50 -> 1.6.58
  - xz 5.8.2 -> 5.8.3
  - expat 2.7.1 -> 2.8.2
  - harfbuzz 11.4.4 -> 14.3.0
  - libunibreak 6.1 -> 7.0
  - libass 0.17.4 -> 0.17.5
  - lame 3.100 -> 4.0
  - libxml2 2.14.5 -> 2.15.3
  - libbluray 1.3.4 -> 1.5.0
  - libaribcaption 1.1.1 -> 1.1.2
  - libav1d 1.5.3 -> 1.5.4
  - libvpl 2.16.0 -> 2.17.0
  - nv-codec-headers 12.2.72.0 -> 13.1.15.0
  - glslang 15.4.0 -> 16.5.0
  - shaderc 2024.1 -> 2026.3
  - dovi_tool 2.3.1 -> 2.3.3
  - libjpeg-turbo 3.1.1 -> 3.2.0
  - lcms2 2.17 -> 2.19.1
  - vulkan-loader 1.3.295 -> 1.4.359
  - libplacebo 7.351.0 -> 7.360.1
  - vvenc 1.13.1 -> 1.14.0
  - svt-av1 3.1.0 -> 4.2.0
  - dovi_tool 2.3.1 -> 2.3.3
- Fix application stcuk when using --pa ( #141 ).
- Change default [--vpp-anime4k-shader](./VCEEncC_Options.en.md#--vpp-anime4k-shader-param1value1param2value2) `out_res` resizer to spline16.
- Fix [--vpp-anime4k-shader](./VCEEncC_Options.en.md#--vpp-anime4k-shader-param1value1param2value2) deblur `strength` argument order and fast-path sigma.
- Speed up [--vpp-anime4k-shader](./VCEEncC_Options.en.md#--vpp-anime4k-shader-param1value1param2value2).
- Fix bilinear upscale interpolation ([--vpp-resize](./VCEEncC_Options.en.md#--vpp-resize-string)).
- Fix LUT3D input domain handling ([--vpp-colorspace](./VCEEncC_Options.en.md#--vpp-colorspace-param1value1param2value2)).
- Fix double application of saturation in [--vpp-tweak](./VCEEncC_Options.en.md#--vpp-tweak-param1value1param2value2).
- Support --timecode with raw output.

## 9.12

- Improve driver load when both old Gen and newer Gen GPUs exists. 
- Follow mid-stream input resolution changes with [--avsw](./VCEEncC_Options.en.md#--avsw-string).
- Add [--adapt-resolution](./VCEEncC_Options.en.md#--adapt-resolution-maxwxmaxh) to set the maximum input resolution for variable-resolution sources.
- Add support to track PMT change.
- Support language exclusion for audio/subtitle track selection ([--audio-copy](./VCEEncC_Options.en.md#--audio-copy-intstringintstring), [--audio-codec](./VCEEncC_Options.en.md#--audio-codec-intstringstringstringstringstringstring), [--sub-copy](./VCEEncC_Options.en.md#--sub-copy-intstringintstring)).
- Fix GPU memory growth with [--vpp-kfm](./VCEEncC_Options.en.md#--vpp-kfm-param1value1param2value2) mode=24 on long encodes.
- Improve memory retention in [--vpp-kfm](./VCEEncC_Options.en.md#--vpp-kfm-param1value1param2value2).
- Output mp4 trailer even if error has occurred.

## 9.11

- Update for VCEEnc.auo2 only.

## 9.10

- Support frame count specification for registered models in [--vpp-onnx](./VCEEncC_Options.en.md#--vpp-onnx-param1value1param2value2).
- Speed up [--vpp-kfm](./VCEEncC_Options.en.md#--vpp-kfm-param1value1param2value2), [--vpp-rtgmc](./VCEEncC_Options.en.md#--vpp-rtgmc-param1value1), and [--vpp-degrain](./VCEEncC_Options.en.md#--vpp-degrain-param1value1).
- Improve mixed RFF source handling in [--vpp-kfm](./VCEEncC_Options.en.md#--vpp-kfm-param1value1param2value2).
- Fix [--vpp-kfm](./VCEEncC_Options.en.md#--vpp-kfm-param1value1param2value2) mode=24 output stall and timestamps.
- Fix chroma Degrain analysis in [--vpp-rtgmc](./VCEEncC_Options.en.md#--vpp-rtgmc-param1value1).
- VCEEnc.auo: Support saving/restoring per-project output settings in AviUtl2.
- VCEEnc.auo: Fix command generation when [--pa](./VCEEncC_Options.en.md#--pa--param1value1param2value2) is set to none.

## 9.09


- Add VPP filters.
  - [--vpp-fft3d](./VCEEncC_Options.en.md#--vpp-fft3d-param1value1param2value2)
  - [--vpp-rife-ov](./VCEEncC_Options.en.md#--vpp-rife-ov-param1value1param2value2)
  - [--vpp-lenscorrection](./VCEEncC_Options.en.md#--vpp-lenscorrection-param1value1param2value2)
  - [--vpp-v360](./VCEEncC_Options.en.md#--vpp-v360-param1value1param2value2)
- Extend [--vpp-onnx](./VCEEncC_Options.en.md#--vpp-onnx-param1value1param2value2) with multi-frame (`frames`) and mask input support.
- Add `custom` parameter support to [--vpp-libplacebo-shader](./VCEEncC_Options.en.md#--vpp-libplacebo-shader-param1value1param2value2).
- Extend options for various VPP filters.
  - [--vpp-knn](./VCEEncC_Options.en.md#--vpp-knn-param1value1param2value2): temporal radius
  - [--vpp-nnedi](./VCEEncC_Options.en.md#--vpp-nnedi-param1value1param2value2): planes
  - [--vpp-mpdecimate](./VCEEncC_Options.en.md#--vpp-mpdecimate-param1value1param2value2): keep
  - [--vpp-tweak](./VCEEncC_Options.en.md#--vpp-tweak-param1value1param2value2): coring and hue range
  - [--vpp-curves](./VCEEncC_Options.en.md#--vpp-curves-param1value1param2value2): interpolation method
  - [--vpp-hqdering](./VCEEncC_Options.en.md#--vpp-hqdering-param1value1param2value2): detailed parameters
  - [--vpp-cas](./VCEEncC_Options.en.md#--vpp-cas-param1value1param2value2): chroma
  - [--vpp-descale](./VCEEncC_Options.en.md#--vpp-descale-param1value1param2value2): effective source size
  - [--vpp-ivtc](./VCEEncC_Options.en.md#--vpp-ivtc-param1value1param2value2): additional parameters
- Support Windows named pipes.
- Speed up [--vpp-rtgmc](./VCEEncC_Options.en.md#--vpp-rtgmc-param1value1), [--vpp-kfm](./VCEEncC_Options.en.md#--vpp-kfm-param1value1param2value2), and [--vpp-degrain](./VCEEncC_Options.en.md#--vpp-degrain-param1value1).
- Fix various VPP filter and color conversion issues.
  [--vpp-rtgmc](./VCEEncC_Options.en.md#--vpp-rtgmc-param1value1), [--vpp-kfm](./VCEEncC_Options.en.md#--vpp-kfm-param1value1param2value2), [--vpp-vinverse](./VCEEncC_Options.en.md#--vpp-vinverse-param1value1param2value2), [--vpp-deband](./VCEEncC_Options.en.md#--vpp-deband-param1value1param2value2), [--vpp-yadif](./VCEEncC_Options.en.md#--vpp-yadif-param1value1), [--vpp-mpdecimate](./VCEEncC_Options.en.md#--vpp-mpdecimate-param1value1param2value2), [--vpp-msharpen](./VCEEncC_Options.en.md#--vpp-msharpen-param1value1param2value2), [--vpp-msmooth](./VCEEncC_Options.en.md#--vpp-msmooth-param1value1param2value2), [--vpp-afs](./VCEEncC_Options.en.md#--vpp-afs-param1value1param2value2), [--vpp-decomb](./VCEEncC_Options.en.md#--vpp-decomb-param1value1param2value2), [--vpp-decimate](./VCEEncC_Options.en.md#--vpp-decimate-param1value1param2value2), [--vpp-colorspace](./VCEEncC_Options.en.md#--vpp-colorspace-param1value1param2value2), [--vpp-anime4k-shader](./VCEEncC_Options.en.md#--vpp-anime4k-shader-param1value1param2value2), and others.
- Fix crashes and infinite loops in chapter parsing, video-less input, etc.
- VCEEnc.auo: Add [--vpp-degrain](./VCEEncC_Options.en.md#--vpp-degrain-param1value1) settings; fix internal audio encoder selection and WAV output issues.

## 9.08

- Add VPP filters.
  - [--vpp-anime4k-shader](./VCEEncC_Options.en.md#--vpp-anime4k-shader-param1value1param2value2)
  - [--vpp-onnx](./VCEEncC_Options.en.md#--vpp-onnx-param1value1param2value2)
- Add model registry (models.json) and list display to [--vpp-onnx](./VCEEncC_Options.en.md#--vpp-onnx-param1value1param2value2). Bundle ONNX Runtime DLLs with VCEEncC.
- Fix [--vpp-degrain](./VCEEncC_Options.en.md#--vpp-degrain-param1value1) ghost on scene-change delayed output (fallback analyze MV/SAD snapshot).
- Mark [--vpp-finedehalo](./VCEEncC_Options.en.md#--vpp-finedehalo-param1value1param2value2) as not supporting interlaced input. (#782)
- Fix various VPP filter, color conversion, and OpenCL issues.
  - [--vpp-ivtc](./VCEEncC_Options.en.md#--vpp-ivtc-param1value1param2value2): frame corruption in expand/mixed path.
  - [--vpp-anime4k-shader](./VCEEncC_Options.en.md#--vpp-anime4k-shader-param1value1param2value2): chroma joint-bilateral OOB on YUV444.
  - [--vpp-decimate](./VCEEncC_Options.en.md#--vpp-decimate-param1value1param2value2): firstPlane sum/max accumulation.
  - [--vpp-nnedi](./VCEEncC_Options.en.md#--vpp-nnedi-param1value1param2value2): prescreen_cubic Y tile stride on Intel iGPU.
  - [--vpp-afs](./VCEEncC_Options.en.md#--vpp-afs-param1value1param2value2): map_filter SRCPTR clamp.
  - [--vpp-subburn](./VCEEncC_Options.en.md#--vpp-subburn-param1value1param2value2): OOB write when subtitle position is negative.
  - [--vpp-deflicker](./VCEEncC_Options.en.md#--vpp-deflicker-param1value1param2value2): filter disabled after scene change.
  - [--vpp-curves](./VCEEncC_Options.en.md#--vpp-curves-param1value1param2value2): LUT boundary clamp and spline coefficient.
  - [--vpp-colorspace](./VCEEncC_Options.en.md#--vpp-colorspace-param1value1param2value2): constant-luminance YUV to RGB conversion.
  - Color conversion (AVX2/SIMD/C) and OpenCL filter/plane operation fixes.
- Fix infinite loop/OOB in Avisynth audio track selection fallback.
- Linux: Enable Anime4K shader build and fix VCEEnc Linux build.

## 9.07

- Add VPP filters.
  - [--vpp-softlight](./VCEEncC_Options.en.md#--vpp-softlight-param1value1param2value2)
  - [--vpp-detailsharpen](./VCEEncC_Options.en.md#--vpp-detailsharpen-param1value1param2value2)
- Extend [--vpp-resize](./VCEEncC_Options.en.md#--vpp-resize-string).
  - Add nis algorithm.
  - Extend jinc, bicubic, and lanczos options.
  - Fix JINC downsampling range.
- Optimize [--vpp-kfm](./VCEEncC_Options.en.md#--vpp-kfm-param1value1param2value2), [--vpp-rtgmc](./VCEEncC_Options.en.md#--vpp-rtgmc-param1value1), [--vpp-dehalo](./VCEEncC_Options.en.md#--vpp-dehalo-param1value1param2value2), [--vpp-edgelevel](./VCEEncC_Options.en.md#--vpp-edgelevel-param1value1param2value2), and [--vpp-knn](./VCEEncC_Options.en.md#--vpp-knn-param1value1param2value2).
- Fix various [--vpp-rtgmc](./VCEEncC_Options.en.md#--vpp-rtgmc-param1value1) and [--vpp-kfm](./VCEEncC_Options.en.md#--vpp-kfm-param1value1param2value2) issues (RFF source frame reference, chroma degrain, degrain reuse, source-match chroma, frame pool exhaustion, source cache).
- Fix [--vpp-nnedi](./VCEEncC_Options.en.md#--vpp-nnedi-param1value1param2value2) reference buffer allocation.
- Fix audio mux timestamps when audio PTS is unset.
- Fix audio sync when libavformat returns negative PTS.
- Support odd crop when output resolution must be even.

## 9.06

- Add many VPP filters, port from QSVEnc.
  - deinterlace
    - [--vpp-kfm](./VCEEncC_Options.en.md#--vpp-kfm-param1value1param2value2)
    - [--vpp-degrain](./VCEEncC_Options.en.md#--vpp-degrain-param1value1)
    - [--vpp-rtgmc](./VCEEncC_Options.en.md#--vpp-rtgmc-param1value1)
    - [--vpp-bwdif](./VCEEncC_Options.en.md#--vpp-bwdif-param1value1)
    - [--vpp-ivtc](./VCEEncC_Options.en.md#--vpp-ivtc-param1value1param2value2)
  - denoise
    - [--vpp-deblock](./VCEEncC_Options.en.md#--vpp-deblock-param1value1param2value2)
    - [--vpp-deflicker](./VCEEncC_Options.en.md#--vpp-deflicker-param1value1param2value2)
    - [--vpp-dehalo](./VCEEncC_Options.en.md#--vpp-dehalo-param1value1param2value2)
    - [--vpp-finedehalo](./VCEEncC_Options.en.md#--vpp-finedehalo-param1value1param2value2)
    - [--vpp-hqdering](./VCEEncC_Options.en.md#--vpp-hqdering-param1value1param2value2)
    - [--vpp-stab](./VCEEncC_Options.en.md#--vpp-stab-param1value1param2value2)
    - [--vpp-hqdn3d](./VCEEncC_Options.en.md#--vpp-hqdn3d-param1value1param2value2)
    - [--vpp-msmooth](./VCEEncC_Options.en.md#--vpp-msmooth-param1value1param2value2)
  - others
    - [--vpp-colorfix](./VCEEncC_Options.en.md#--vpp-colorfix-param1value1param2value2)
    - [--vpp-chromashift](./VCEEncC_Options.en.md#--vpp-chromashift-param1value1param2value2)
    - [--vpp-vinverse](./VCEEncC_Options.en.md#--vpp-vinverse-param1value1param2value2)
    - [--vpp-cas](./VCEEncC_Options.en.md#--vpp-cas-param1value1param2value2)
    - [--vpp-descale](./VCEEncC_Options.en.md#--vpp-descale-param1value1param2value2)
    - [--vpp-msharpen](./VCEEncC_Options.en.md#--vpp-msharpen-param1value1param2value2)
    - [--vpp-maa](./VCEEncC_Options.en.md#--vpp-maa-param1value1param2value2)
    - Add fsr1/gauss to [--vpp-resize](./VCEEncC_Options.en.md#--vpp-resize-string)
- Add [--cl-perf-timeline](./VCEEncC_Options.en.md#--cl-perf-timeline-float) and extend [--cl-perf-dump](./VCEEncC_Options.en.md#--cl-perf-dump-dir) with AMD/RGA support.
- Add sigmoid and input colorspace options to [--vpp-libplacebo-shader](./VCEEncC_Options.en.md#--vpp-libplacebo-shader-param1value1param2value2).
- Automatically disable output thread when [--lowlatency](./VCEEncC_Options.en.md#--lowlatency) is specified.
- Add [--vpy-assume-script-dir](./VCEEncC_Options.en.md#--vpy-assume-script-dir) to resolve relative paths in .vpy scripts.
- Speed up various VPP filters including [--vpp-degrain](./VCEEncC_Options.en.md#--vpp-degrain-param1value1), [--vpp-smooth](./VCEEncC_Options.en.md#--vpp-smooth-param1value1param2value2), [--vpp-pmd](./VCEEncC_Options.en.md#--vpp-pmd-param1value1param2value2), and [--vpp-unsharp](./VCEEncC_Options.en.md#--vpp-unsharp-param1value1param2value2).
- Reduce [--vpp-kfm](./VCEEncC_Options.en.md#--vpp-kfm-param1value1param2value2) memory usage.
- Reduce pipe latency.
- Fix interlace detection.
- Propagate VPP filter output metadata correctly.
- Fix index calculation errors in [--vpp-knn](./VCEEncC_Options.en.md#--vpp-knn-param1value1param2value2) and [--vpp-nlmeans](./VCEEncC_Options.en.md#--vpp-nlmeans-param1value1param2value2).
- Fix subtitles not passed to [--vpp-subburn](./VCEEncC_Options.en.md#--vpp-subburn-param1value1param2value2) when no audio processing is performed.
- Suppress PTS sorting of bitmap subtitles (PGS etc.) to fix [--vpp-subburn](./VCEEncC_Options.en.md#--vpp-subburn-param1value1param2value2) with Blu-ray MPEG-TS input.
- Fix libopus/ffmpeg encoding of 5.1/7.1 surround audio.
- Fix neroaacenc 2-pass output.
- Improve VapourSynth log output.
- Linux: Improve VapourSynth module discovery.
- Linux: Enable static linking of libplacebo/libvmaf and VMAF build/run.
- Linux: Update install guide and meson dependency checks.

## 9.05

- Improve multi-channel audio layout detection.
- Enable [--repeat-headers](./VCEEncC_Options.en.md#--repeat-headers), [--aud](./VCEEncC_Options.en.md#--aud), and [--enforce-hrd](./VCEEncC_Options.en.md#--enforce-hrd) when the selected [--dolby-vision-profile](./VCEEncC_Options.en.md#--dolby-vision-profile-string-hevc-av1) requires them.
- Enable [--parallel](./VCEEncC_Options.en.md#--parallel-int-or-string) file-split parallel encoding on Linux systems.
- Document Ubuntu 24.04 AMF workaround in [Install](./Install.en.md).

## 9.04

- Fix DTS-X not being copyable.
- Show AMF initialization failure in [--check-hw](./VCEEncC_Options.en.md#--check-hw-int).
- Fix error during E-AC3 encode finish.
- Add [--muxer-add-cmd](./VCEEncC_Options.en.md#--muxer-add-cmd) to write encoder options to encoding_tool in muxer metadata.
- Extend [--audio-bitrate](./VCEEncC_Options.en.md#--audio-bitrate-intstringint) to allow specifying bitrate per channel layout (e.g. stereo:256,5.1:640).
- Improve log output for audio bitrate.
- Linux: Fix GPU selection and OpenCL handling in normal encode.
- Linux: Fix AMF/Vulkan initialization and feature detection.
- Linux: Fix VapourSynth input reading.
- Linux: Fix possible SIGPIPE (141) exit in multi-GPU environment.
- Linux: Migrate build to meson.
- Linux: Revisit event handling.
- Update Chinese translation. ( #137 )

## 9.03

- Add support for Vapoursynth API V4.
- Add option to encode only when input audio codec differs from codec specified by [--audio-codec](./VCEEncC_Options.en.md#--audio-codec-intstringstringstringstringstringstring). ([--audio-encode-other-codec-only](./VCEEncC_Options.en.md#--audio-encode-other-codec-only))

## 9.02

- Add [--fallback-bitdepth](./VCEEncC_Options.en.md#--fallback-bitdepth) to automatically fall back to 8-bit when 10-bit encoding is not supported by any available GPU.
- Fix H.264 encoding errors when outputting to RTMP/FLV.
- Fix AV1 level detection returning incorrect values.
- Update AMF to 1.5.0. Requires AMD Radeon Software Adrenalin Edition 25.10.2 or later.
- Fix a possible freeze in VCEEnc.auo when external audio encoders receive 32-bit float audio output.
- Fix memory leak when using --ssim, --psnr. ( #135 )

## 9.01

- Improve device initialization and add more debug logs. ( #132 )
- Improve DX11 device initialization to not detect virtual/remote adaptors.
- Improve progress indicator when using [--parallel](./VCEEncC_Options.en.md#--parallel-int-or-param1value1param2value2).
- Add support for using [--parallel](./VCEEncC_Options.en.md#--parallel-int-or-param1value1param2value2) with multiple pipes.
- Avoid unintended fps values when front of input file is corrupted.
- Improve handling when input files have negative pts.
- Improve quality of burned in subtitles in [--vpp-subburn](./VCEEncC_Options.en.md#--vpp-subburn-param1value1param2value2) processing by changing libass initialization method.
- Update rpm build environment to fedora41.

## 9.00

- Fix ```-u slower``` not working and set to ```-u slow``` for H.264/HEVC encoding. ( #134 )
- Add [--aud](./VCEEncC_Options.en.md#--aud), [--repeat-headers](./VCEEncC_Options.en.md#--repeat-headers). ( #133 )
- Add feature to use filters with avcodec encoders.
  - Available with ```-c av_xxx```
    Example: [-c](./VCEEncC_Options.en.md#-c---codec-string) av_libsvtav1 [--avcodec-prms](./VCEEncC_Options.en.md#--avcodec-prms-string) "preset=6,crf=30,svtav1-params=enable-variance-boost=1:variance-boost-strength=2"
    Other usable options include av_libvvenc, av_libvpx-vp9, etc.
- Add QSVEnc.auo2 with official support for AviUtl2.
- Improve --vpp-subburn quality for moving subtitles.
- Update ffmpeg libraries. (Windows)
  - ffmpeg 7.1+ (20240822) -> 8.0
  - libpng 1.6.44 -> 1.6.50
  - expat 2.6.2 -> 2.7.1
  - fribidi 1.0.11 -> 1.0.16
  - libogg 1.3.5 -> 1.3.6
  - libxml2 2.12.6 -> 2.14.5
  - libvpl 2.13.0 -> 2.15.0
  - libvpx 1.14.1 -> 1.15.2
  - dav1d 1.4.3 -> 1.5.1
  - libxxhash 0.8.2 -> 0.8.3
  - glslang 15.0.0 -> 15.4.0
  - dovi_tool 2.1.2 -> 2.3.1
  - libjpeg-turbo 2.1.0 -> 3.1.1
  - lcms2 2.16 -> 2.17
  - zimg 3.0.5 -> 3.0.6
  - libplacebo 7.349.0 -> 7.351.0
  - libsvtav1 3.1.0 (new!) x64 only
  - libvvenc 1.13.1 (new!) x64 only
  - libass 0.9.0 -> 0.17.4 (x64), 0.14.0 (x86)
  - harfbuzz 11.4.4 (new)
  - libunibreak 6.1 (new)
  - Remove mmt/tlv patch

## 8.38

- Fix 10-bit processing in [--vpp-afs](./VCEEncC_Options.en.md#--vpp-afs-param1value1param2value2).
- Improve precision of [--vpp-afs](./VCEEncC_Options.en.md#--vpp-afs-param1value1param2value2).
- Updates for VCEEnc.auo (AviUtl/AviUtl2 plugin).

## 8.37

- Add raw output. (-c raw)
- Switch to sw decode when hw decode fails to start. ( #101 )

## 8.36

- Fix black/white processing in 10-bit depth for [--vpp-edgelevel](./VCEEncC_Options.en.md#--vpp-edgelevel-param1value1param2value2).
- Improve interlace detection when using [--avsw](./VCEEncC_Options.en.md#--avsw-string).
- Fixed an issue with [--vpp-decimate](./VCEEncC_Options.en.md#--vpp-decimate-param1value1param2value2) where timestamp and duration of frames became incorrect due to improper handling of the final frame's timing.
- Use thread pool to prevent unlimited OpenCL build threads.
- Improve stability of [--parallel](./VCEEncC_Options.en.md#--parallel-int-or-param1value1param2value2). ( #248 )

## 8.35

- Improve audio and video synchronization to achieve more uniform mixing when muxing with subtitles or data tracks.
- Improve invalid input data hadling to avoid freeze when "failed to run h264_mp4toannexb bitstream filter" error occurs.
  Now properly exits with error.
- Add support for uyvy as input color format.
- Improve B-frame settings in AV1 encoding. ( #120 )
- Automatically disable --parallel when number of encoders is 1 when using ```--parallel auto```.

## 8.34

- Add support for SAR (Sample Aspect Ratio) in AV1 encoding (on container side).
- Fix B-frame QP value in AV1 encoding.

## 8.33

- Update AMF to 1.4.36.
  Requires AMD Radeon Software Adrenalin Edition 25.1.1 or later.
- Add ```slower``` option to ([--preset](./VCEEncC_Options.en.md#-u---preset)) for H.264/HEVC.
- Add parallel encoding feature with file splitting. ([--parallel](./VCEEncC_Options.en.md#--parallel-int-or-param1value1param2value2), Windows only)
- Add support for ISO 639-2 T-codes in language code specification.
- Continue processing even when DirectX11/Vulkan initialization fails.
- Fix timestamps occasionally becoming incorrect when using [--seek](./VCEEncC_Options.en.md#--seek-intintintint) with certain input files.
- Fix --qvbr not reflected properly. ( #115 )
- Fix error when AMD GPU is not recognized as first GPU in Vulkan.

## 8.32

- Fix [--dolby-vision-rpu](./VCEEncC_Options.en.md#--dolby-vision-rpu-string) in AV1 encoding.

## 8.31

- Fix some codecs not being able to decode with [--avsw](./VCEEncC_Options.en.md#--avsw) since version 8.29.
- Add options 10.0, 10.1, 10.2, 10.4 to [--dolby-vision-profile](./VCEEncC_Options.en.md#--dolby-vision-profile-string-hevc-av1).
- Fix [--dolby-vision-profile](./VCEEncC_Options.en.md#--dolby-vision-profile-string-hevc-av1) not working with inputs other than avhw/avsw.

## 8.30

- Fix --avsw not working in VCEEnc 8.29.

## 8.29

- Fix colormatrix/colorprim/transfer/SAR not written properly when writing into container format.

## 8.28

- Fix some case that audio not being able to play when writing to mkv using --audio-copy.
- Fix colormatrix/colorprim/transfer not set properly in some cases. ( #114 )
- Add check for --level and --max-bitrate.

## 8.27

- Avoid width field in mp4 Track Header Box getting 0 when SAR is undefined.

## 8.26

- Fix some of the parameters of [--vpp-libplacebo-tonemapping](./VCEEncC_Options.en.md#--vpp-libplacebo-tonemapping-param1value1param2value2) not working properly.
- Fix [--trim](./VCEEncC_Options.en.md#--trim-intintintintintint) being offset for a few frames when input file is a "cut" file (which does not start from key frame) and is coded using OpenGOP.

## 8.25

- Fix --dolby-vision-rpu from file (not copy) corrupted from VCEEnc 8.24.

## 8.24

- Update AMF to 1.4.35.
  Requires AMD Radeon Software Adrenalin Edition 24.9.1 or later.
- Add support for AV1 [--bframes](./VCEEncC_Options.en.md#-b---bframes-int) and [--adapt-minigop](./VCEEncC_Options.en.md#--adapt-minigop-h264av1) for upcoming VCN5 hardware.
- Update ffmpeg libraries. (Windows)
  - ffmpeg 7.0 -> 20240822
  - dav1d 1.4.1 -> 1.4.3
  - libvpl 2.11.0 -> 2.12.0
  - libvpx 2.14.0
- Improve auto GPU device selection on multi GPU environments.
  Now will be able to select unutilized GPU more correctly.
- Now [--temporal-layers](./VCEEncC_Options.en.md#--temporal-layers-int-hevcav1) can also be used for HEVC encoding. ( #112 )
- Add Linux support for auto GPU device selection on multi GPU environments.
- Add feature to copy Dolby Vision profile from input file. ([--dolby-vision-profile](./VCEEncC_Options.en.md#--dolby-vision-profile-string-hevc-av1) copy)
  Supported on Windows and Ubuntu 24.04.
- Add feature to copy Dolby Vision rpu metadata from input HEVC file. ([--dolby-vision-rpu](./VCEEncC_Options.en.md#--dolby-vision-rpu-string-hevc-av1) copy)
- Now [--dolby-vision-rpu](./VCEEncC_Options.en.md#--dolby-vision-rpu-string-hevc-av1) and [--dhdr10-info](./VCEEncC_Options.en.md#--dhdr10-info-string-hevc-av1) can be used together.
- Add option to set active area offsets to 0 for dolby vision rpu metadata.
- Fix invalid value not returning error when using [--dolby-vision-profile](./VCEEncC_Options.en.md#--dolby-vision-profile-string-hevc-av1) .
- Now [--dolby-vision-rpu](./VCEEncC_Options.en.md#--dolby-vision-rpu-string-hevc-av1) copy will automatically convert to dolby vision profile 8 when input files is dolby vision profile 7 using libdovi.
- Improve AV1 output when using [--dhdr10-info](./VCEEncC_Options.en.md#--dhdr10-info-string-hevc-av1).
- Changed implementation of [--dhdr10-info](./VCEEncC_Options.en.md#--dhdr10-info-string-hevc-av1) to work on Linux.
  Changed to use libhdr10plus instead of hdr10plus_gen.exe.
- Add libplacebo resize filters for Windows build (--vpp-resize).
- Add custom shader filter using libplacebo. ([--vpp-libplaceo-shader](./VCEEncC_Options.en.md#--vpp-libplacebo-shader-param1value1param2value2))
- Add deband filter by libplacebo. ([--vpp-libplacebo-deband](./VCEEncC_Options.en.md#--vpp-libplacebo-deband-param1value1param2value2))
- Add tone mapping filter by libplacebo. ([--vpp-libplacebo-tonemapping](./VCEEncC_Options.en.md#--vpp-libplacebo-tonemapping-param1value1param2value2))
- Avoid "failed to get header." error on some HEVC input files.
  When H.264/HEVC header cannot be extracted, it can be now retrieved from the actual data packets.
- Fix help of [--vpp-smooth](./VCEEncC_Options.en.md#--vpp-smooth-param1value1param2value2) showing wrong value range for qp option.
- Fix [--vpp-transform](./VCEEncC_Options.en.md#--vpp-transform-param1value1param2value2) causing illegal memory access error when width or height cannot be divided by 64.
- Fix timestamp error caused when using [--vpp-afs](./VCEEncC_Options.en.md#--vpp-afs-param1value1param2value2) with VFR inputs.
- Fix seek issue caused by audio getting muxed to a different fragment than the video at the same time, due to insufficient buffer for audio mux.
- Fix muxer error copying PGS subtitles (using --sub-copy) when the input has unsorted subtitle packets.
  Now is able to avoid "Application provided invalid, non monotonically increasing dts to muxer" error.
- Fix skipframe log being shown always on. ( #112 )
- Fix crush when aborting with Ctrl+C. ( #111 )
- Change log behavior.

## 8.23

- Update AMF to 1.4.34.
  Requires AMD Radeon Software Adrenalin Edition 24.6.1 or later.
- Update to ffmpeg libs to 7.0 on Windows.
  - ffmpeg 6.1 -> 7.0
  - libpng 1.4.0 -> 1.4.3
  - expat 2.5.0 -> 2.6.2
  - opus 1.4 -> 1.5.2
  - libxml2 2.12.0 -> 2.12.6
  - dav1d 1.3.0 -> 1.4.1
  - libvpl 2.11.0 (new!)
  - nv-codec-headers 12.2.72.0 (new!)
- Add new denoise filter ([--vpp-fft3d](./VCEEncC_Options.en.md#--vpp-fft3d-param1value1param2value2))
- Add new denoise filter. ([--vpp-nlmeans](./VCEEncC_Options.en.md#--vpp-nlmeans-param1value1param2value2))
- Add new deinterlace filter. ([--vpp-decomb](./VCEEncC_Options.en.md#--vpp-decomb-param1value1param2value2)).
- Add per channel options to [--vpp-tweak](./VCEEncC_Options.en.md#--vpp-tweak-param1value1param2value2).
- Add frame rate conversion filter. ([--vpp-frc](./VCEEncC_Options.en.md#--vpp-frc-param1value1param2value2))
- Add ```ignore_sar``` options to [--output-res](output-res).
- Add option to specify portable VapourSynth dir when using vpy reader. ([--vsdir](./VCEEncC_Options.en.md#--vsdir-string))
- Extend [--audio-resampler](./VCEEncC_Options.en.md#--audio-resampler-string) to take extra options.
- Now [--avsw](./VCEEncC_Options.en.md#--avsw-string) can specify the decoder name to be used.
- When [--audio-bitrate](./VCEEncC_Options.en.md#--audio-bitrate-intstringint) is not specified, let codec decide it's bitrate instead of setting a default bitrate of 192kbps.
- Improve audio channel selection when output codec does not support the same audio channels as the input audio.
- Improve Windows language locale settings.
- Don't process audio/subtitle/data tracks specified by [--audio-bitrate](./VCEEncC_Options.en.md#--audio-bitrate-intstringint) or [--audio-copy](./VCEEncC_Options.en.md#--audio-copy-intstringintstring).
- Improve handling of missing partial frame timestamps.
- Slightly improve performance of [--vpp-smooth](./VCEEncC_Options.en.md#--vpp-smooth-param1value1param2value2) and [--vpp-denoise-dct](./VCEEncC_Options.en.md#--vpp-denoise-dct-param1value1param2value2).
- Fix crush of y4m reader when width cannot be divided by 16.
- Fix encode freezing when [--avsw](./VCEEncC_Options.en.md#--avsw-string), [--pa](./VCEEncC_Options.en.md#--pa--param1value1param2value2), [--vpp-resize](./VCEEncC_Options.en.md#--vpp-resize-string) amf_* are used at the same time. ( #103 )
- Fix seek issue caused by audio getting muxed to a different fragment than the video at the same time, due to insufficient buffer for audio mux. ( #109 )

## 8.22

- Add new noise reduction filter. (--vpp-denoise-dct)
- Add option to specify audio by quality. ( --audio-quality )
- Fix spline16/36/64 resize might have crushed on some environments.
- Fix --vpp-smooth creating artifacts when run on RDNA3 GPUs.
- Fix --vpp-smooth strength did not match that of 8-bit output when 10-bit output.
- Fix problem when bitrate and max-bitrate is both set to 0. ( #102 )
- Fix debug log output of --vpp-smooth.
- Fix debug log output of --vpp-colorspace.
- Changed default value of --avsync from cfr to auto, which does not fit the actual situation.

## 8.21

- Update windows libav* dlls.
  - ffmpeg 5.1 -> 6.1
  - libpng 1.3.9 -> 1.4.0
  - opus 1.3.1 -> 1.4
  - libsndfile 1.2.0 -> 1.2.2
  - libxml2 2.10.3 -> 2.12.0
  - dav1d 1.0.0 -> 1.3.0
  - libaribcaption 1.1.1 (new!)

- Avoid crush from VCEEnc 8.17 on systems which does not support AVX2.
- Improved progress display when --seek is used.
- Fix --option-file error when target file is empty.
- Changed --audio-delay to allow passing in decimal points.
- Improve AAC copy handling when muxing into mpegts.
- Remove ```--caption2ass```.
  Equivalent processing can be done by ```--sub-codec ass#sub_type=ass,ass_single_rect=true```.
