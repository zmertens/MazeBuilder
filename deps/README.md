# Vendored dependencies

## stb_image

`stb/stb_image.h` is stb_image v2.29 from
[stb](https://github.com/nothings/stb), used by the image output tests.

The vendored copy has a local change in `stbi__parse_png_file`: non-paletted
PNG transparency chunks reject more than three image channels, and both
transparency loops explicitly bound their three-element arrays. This makes the
existing channel bound explicit for GCC's warnings-as-errors build. Preserve or
re-evaluate these changes when updating the vendored header.
