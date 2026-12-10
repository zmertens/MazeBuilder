// Draws the maze image but discards wall pixels so the parallax layer shows through.
// Floor pixels next to a wall get a pulsing neon edge, and the goal emits an expanding ring.

uniform sampler2D texture;
uniform vec3 wallColor;
uniform vec2 texSize;  // maze image size in pixels
uniform vec2 goalPx;   // goal position in image pixels
uniform float cell;    // one maze cell in pixels
uniform float time;    // seconds

bool is_wall(vec2 uv)
{
    return distance(texture2D(texture, uv).rgb, wallColor) < 0.01;
}

void main()
{
    vec2 uv = gl_TexCoord[0].xy;
    vec4 pixel = texture2D(texture, uv);
    if (is_wall(uv))
    {
        discard;
    }

    vec2 e = 2.0 / texSize;
    float edge = float(is_wall(uv + vec2(e.x, 0.0)) || is_wall(uv - vec2(e.x, 0.0)) ||
                       is_wall(uv + vec2(0.0, e.y)) || is_wall(uv - vec2(0.0, e.y)));
    float edge_glow = edge * (0.5 + 0.5 * sin(time * 3.0 + dot(uv, texSize) * 0.1));

    float s = fract(time * 0.5);
    float ring = exp(-abs(length(uv * texSize - goalPx) - s * cell * 5.0) / (cell * 0.2)) * (1.0 - s);

    vec3 rgb = pixel.rgb + vec3(0.1, 0.6, 1.0) * edge_glow * 0.35 + vec3(1.0, 0.8, 0.3) * ring * 0.6;
    gl_FragColor = gl_Color * vec4(rgb, pixel.a);
}
