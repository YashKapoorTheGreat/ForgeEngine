#!/usr/bin/env python3
"""Compile GLSL shaders in engine/render/shaders to SPIR-V and regenerate RenderShaders.hpp."""

import pathlib
import struct
import subprocess
import sys

ROOT = pathlib.Path(__file__).resolve().parent.parent
SHADERS_DIR = ROOT / "engine" / "render" / "shaders"
OUT_HPP = ROOT / "engine" / "render" / "src" / "RenderShaders.hpp"
GLSLC = r"C:\VulkanSDK\1.4.350.0\Bin\glslc.exe"

SHADERS = [
    ("fullscreen.vert", "kFullscreenVertSpv"),
    ("sky.vert", "kSkyVertSpv"),
    ("sky.frag", "kSkyFragSpv"),
    ("shadow.vert", "kShadowVertSpv"),
    ("shadow.frag", "kShadowFragSpv"),
    ("pbr.vert", "kPbrVertSpv"),
    ("pbr.frag", "kPbrFragSpv"),
    ("id.vert", "kIdVertSpv"),
    ("id.frag", "kIdFragSpv"),
    ("ssao.frag", "kSsaoFragSpv"),
    ("ssao_blur.frag", "kSsaoBlurFragSpv"),
    ("bloom_bright.frag", "kBloomBrightFragSpv"),
    ("bloom_blur.frag", "kBloomBlurFragSpv"),
    ("post.frag", "kPostFragSpv"),
    ("particle.vert", "kParticleVertSpv"),
    ("particle.frag", "kParticleFragSpv"),
    ("sprite2d.vert", "kSprite2DVertSpv"),
    ("sprite2d.frag", "kSprite2DFragSpv"),
    ("debug_line.vert", "kDebugLineVertSpv"),
    ("debug_line.frag", "kDebugLineFragSpv"),
]


def main() -> int:
    lines = [
        "#pragma once",
        "#include <array>",
        "#include <cstdint>",
        "",
        "namespace forge::render::shaders {",
    ]

    for filename, symbol in SHADERS:
        src = SHADERS_DIR / filename
        spv = SHADERS_DIR / f"{filename}.spv"
        if not src.exists():
            print(f"Missing shader: {src}", file=sys.stderr)
            return 1
        cmd = [GLSLC, str(src), "-o", str(spv)]
        res = subprocess.run(cmd, capture_output=True, text=True)
        if res.returncode != 0:
            print(f"glslc failed for {filename}:\n{res.stderr}", file=sys.stderr)
            return res.returncode

        raw = spv.read_bytes()
        if len(raw) % 4 != 0:
            print(f"Invalid SPIR-V length for {spv}", file=sys.stderr)
            return 1
        words = struct.unpack(f"<{len(raw) // 4}I", raw)
        lines.append(f"inline constexpr std::array<std::uint32_t, {len(words)}> {symbol} = {{")
        lines.append("    " + ", ".join(f"0x{w:08X}u" for w in words))
        lines.append("};")
        print(f"Compiled {filename} -> {len(words)} words")

    lines.append("} // namespace forge::render::shaders")
    lines.append("")
    OUT_HPP.write_text("\n".join(lines), encoding="utf-8")
    print(f"Wrote {OUT_HPP}")
    return 0


if __name__ == "__main__":
    raise SystemExit(main())
