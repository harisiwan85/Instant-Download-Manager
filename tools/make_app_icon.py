import os
from PIL import Image

root = os.path.dirname(os.path.dirname(os.path.abspath(__file__)))
os.chdir(root)

src = Image.open("icon.png").convert("RGBA")
bbox = src.getbbox()
print("source", src.size, "bbox", bbox)
crop = src.crop(bbox)
w, h = crop.size
side = max(w, h)
pad = int(side * 0.05)
canvas_side = side + pad * 2
canvas = Image.new("RGBA", (canvas_side, canvas_side), (0, 0, 0, 0))
canvas.paste(crop, ((canvas_side - w) // 2, (canvas_side - h) // 2), crop)

sizes = [16, 20, 24, 32, 40, 48, 64, 128, 256]
for s in sizes:
    img = canvas.resize((s, s), Image.LANCZOS)
    img.save(f"assets/app-{s}.png")
canvas.resize((256, 256), Image.LANCZOS).save("assets/app.png")
imgs = [Image.open(f"assets/app-{s}.png").convert("RGBA") for s in sizes]
imgs[-1].save("assets/app.ico", format="ICO", sizes=[(s, s) for s in sizes], append_images=imgs[:-1])
print("app icon generated from icon.png")
