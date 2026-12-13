# Vendored dependencies

## stb_image

`stb/stb_image.h` is stb_image v2.29 from
[stb](https://github.com/nothings/stb), used by the image output tests.

The vendored copy has a local change in `stbi__parse_png_file`: non-paletted
PNG transparency chunks reject more than three image channels. This makes the
existing channel bound explicit for GCC 15's warnings-as-errors build. Preserve
or re-evaluate this change when updating the vendored header.
