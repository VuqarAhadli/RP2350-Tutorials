import os
from PIL import Image

file = '/Users/vugar/Desktop/Prediction.png'
variable = 'photo' #don't change

width = 256
heigth = 256

img = Image.open(file)
img = img.resize((width, heigth), Image.LANCZOS)

img = img.convert("RGB")

img.save("photo_resized.jpg", quality=95) 

pixels = list(img.get_flattened_data())

file = "photo_resized.jpg"

with open(file, "rb") as f:
    data = f.read()

with open("photo.h", "w") as output:
    output.write(f"#ifndef PHOTO_H\n#define PHOTO_H\n\n")
    output.write(f'#include <stdint.h>\n\n')
    output.write(f'static const uint16_t __attribute__((aligned(4))) {variable}[] = {{\n    ')

    for idx, (r, g, b)  in enumerate(pixels):
        byte = ((r & 0xF8) << 8) | ((g & 0xFC) << 3) | (b >> 3)
        output.write(f"0x{byte:04X}")
        if idx < len(pixels) - 1:
            output.write(", ")
        if (idx + 1) % 64 == 0:
            output.write('\n    ')
    
    output.write(f'\n}};\n\n')
    output.write(f"\n\n#endif")
