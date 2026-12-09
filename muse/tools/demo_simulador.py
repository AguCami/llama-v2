#!/usr/bin/env python3
"""Graba una demo de la llama en el simulador del SDK (sin placa).

Arma un escenario con una captura cada 40 ms (el cuadro de la interfaz):
arranque, cinco cambios de look con triple toque, escuchar, pensar, hablar,
un mimo y apagado. Despues junta los cuadros en MP4 y GIF con ffmpeg.

Antes: muse/setup.sh y compilar el simulador (ver muse/README.md).
  python3 muse/tools/demo_simulador.py [carpeta_de_salida]
  MUSE_SIM=otro/muse_simulator python3 muse/tools/demo_simulador.py [carpeta]
"""
import math, os, subprocess, sys

here = os.path.dirname(os.path.abspath(__file__))
# MUSE_SIM: otro simulador (por ejemplo, uno compilado con el avatar original).
sim = os.environ.get("MUSE_SIM") or os.path.join(here, "..", "muse-gadget-sdk", "esp32", "simulator", "build", "muse_simulator")
out = os.path.abspath(sys.argv[1] if len(sys.argv) > 1 else "demo")
os.makedirs(out, exist_ok=True)
FR = 40

lines = ["face=boot", "wifi=connected", "ble=connected", "paired=true",
         "battery=72", "usb=false", "clock=10:09"]
n = 0


def frames(ms, level=None):
    global n
    for i in range(ms // FR):
        if level:
            lines.append("level=%.2f" % level(i * FR / 1000))
        lines.append("advance=%d" % FR)
        lines.append("shot=%s/f%04d.ppm" % (out, n))
        n += 1


def triple_tap():
    for _ in range(3):
        lines.append("tap=120,150")
        frames(120)


frames(1800)
lines.append("face=idle")
frames(1600)
for _ in range(5):
    triple_tap()
    frames(1300)
lines.append("face=listening")
frames(2600, lambda t: 0.25 + 0.6 * abs(math.sin(t * 5.3)) * (0.5 + 0.5 * math.sin(t * 1.7)))
lines += ["level=0", "face=thinking"]
frames(2600)
lines += ["subs=Hola! Soy tu llama.", "face=speaking"]
frames(3200, lambda t: max(0, min(1, 0.55 + 0.45 * math.sin(t * 17) * math.sin(t * 3.1))))
lines += ["subs=off", "level=0", "face=idle"]
frames(600)
lines.append("tap=120,150")
frames(1600)
lines.append("face=off")
frames(2400)

scenario = os.path.join(out, "demo.txt")
open(scenario, "w").write("\n".join(lines) + "\n")
env = dict(os.environ, MUSE_SIM_BOARD="lcd183", SDL_VIDEODRIVER="dummy")
subprocess.run([sim, "--headless", "--scenario", scenario], env=env, check=True,
               stdout=subprocess.DEVNULL, stderr=subprocess.DEVNULL)
pattern = os.path.join(out, "f%04d.ppm")
subprocess.run(["ffmpeg", "-loglevel", "error", "-y", "-framerate", "25", "-i", pattern, "-vf",
                "scale=480:568:flags=neighbor,pad=520:608:20:20:color=0x1c1c22",
                "-c:v", "libx264", "-pix_fmt", "yuv420p", "-crf", "18",
                os.path.join(out, "llama_demo.mp4")], check=True)
subprocess.run(["ffmpeg", "-loglevel", "error", "-y", "-framerate", "25", "-i", pattern, "-vf",
                "fps=12.5,split[a][b];[a]palettegen=max_colors=128[p];[b][p]paletteuse=dither=none",
                os.path.join(out, "llama_demo.gif")], check=True)
print("%d cuadros; listo: %s/llama_demo.mp4 y .gif" % (n, out))
