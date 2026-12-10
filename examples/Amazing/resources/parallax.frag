// Neon parallax by nimitz (twitter: @stormoid)
// https://www.shadertoy.com/view/XssXz4
// License Creative Commons Attribution-NonCommercial-ShareAlike 3.0 Unported License
// Contact the author for other licensing options

#ifdef GL_ES
precision highp float;
#endif

uniform vec2 iResolution;
uniform float iTime;
uniform float iOffset;
uniform sampler2D maze;
uniform vec4 mazeRect;   // maze sprite bounds in pixels (x, y, w, h), y from top
uniform vec3 wallColor;
uniform float cellUv;    // one maze cell as a fraction of the texture width
uniform vec3 balls[24];  // ball x, y in pixels (y from top), z = 1 for hostile balls

#define t iTime

float pulse(float cn, float wi, float x)
{
	return 1.-smoothstep(0., wi, abs(x-cn));
}

float hash11(float n)
{
    return fract(sin(n)*43758.5453);
}

vec2 hash22(vec2 p)
{
    p = vec2( dot(p,vec2(127.1, 311.7)), dot(p,vec2(269.5, 183.3)));
	return fract(sin(p)*43758.5453);
}

vec2 field(in vec2 p)
{
	vec2 n = floor(p);
	vec2 f = fract(p);
	vec2 m = vec2(1.);
	vec2 o = hash22(n)*0.17;
	vec2 r = f+o-0.5;
	float d = abs(r.x) + abs(r.y);
	if(d<m.x)
    {
		m.x = d;
		m.y = hash11(dot(n,vec2(1., 2.)));
	}
	return vec2(m.x,m.y);
}

// Average of the non-wall maze colors around this pixel
vec3 sampleMaze(vec2 fragCoord)
{
	vec2 px = vec2(fragCoord.x, iResolution.y - fragCoord.y);
	vec2 muv = (px - mazeRect.xy) / mazeRect.zw;
	vec3 sum = vec3(0.);
	float n = 0.;
	for(int j=-2; j<=2; j++)
	for(int i=-2; i<=2; i++)
	{
		vec3 c = texture2D(maze, clamp(muv + vec2(i,j)*cellUv, 0., 1.)).rgb;
		float w = step(0.01, distance(c, wallColor));
		sum += c*w;
		n += w;
	}
	return n > 0. ? sum/n : vec3(1.);
}

void mainImage( out vec4 fragColor, in vec2 fragCoord )
{
	vec2 uv = fragCoord.xy / iResolution.xy-0.5;
	uv.x *= iResolution.x/iResolution.y*0.9;
	uv *= 4.;
	
	vec2 p = uv*.01;
	p *= 1./(p-1.);
	
	//global movement
	uv.y += t*3.2;
	uv.x += sin(t*0.3)*0.8;
	uv.x += iOffset * 0.18;
	vec2 buv = uv;
	
	float rz = 0.;
	vec3 col = vec3(0.);
	for(float i=1.; i<=26.; i++)
	{
		vec2 rn = field(uv);
		uv -= p*(i-25.)*0.2;
		rn.x = pulse(0.35,.02, rn.x+rn.y*.15);
		col += rn.x*vec3(sin(rn.y*10.), cos(rn.y)*0.2,sin(rn.y)*0.5);
	}
	
	//animated grid
	buv*= mat2(0.707,-0.707,0.707,0.707);
	float rz2 = .4*(sin(buv*10.+1.).x*40.-39.5)*(sin(uv.x*10.)*0.5+0.5);
	vec3 col2 = vec3(0.2,0.4,2.)*rz2*(sin(2.+t*2.1+(uv.y*2.+uv.x*10.))*0.5+0.5);
	float rz3 = .3*(sin(buv*10.+4.).y*40.-39.5)*(sin(uv.x*10.)*0.5+0.5);
	vec3 col3 = vec3(1.9,0.4,2.)*rz3*(sin(t*4.-(uv.y*10.+uv.x*2.))*0.5+0.5);
	
	col = max(max(col,col2),col3);
	col *= 0.4 + 1.6*sampleMaze(fragCoord);
	float vignette = smoothstep(1.2, 0.15, length(uv));
	col *= mix(0.55, 1.15, vignette);
	col += vec3(0.05, 0.03, 0.08);

	// Balls light up the walls around them
	vec2 px = vec2(fragCoord.x, iResolution.y - fragCoord.y);
	float cell = cellUv * mazeRect.z;
	for(int i=0; i<24; i++)
	{
		float d = length(px - balls[i].xy);
		col += mix(vec3(0.1,0.9,0.3), vec3(1.,0.15,0.1), balls[i].z) * 0.6 * exp(-d/(cell*1.5));
	}
	
	fragColor = vec4(col,1.0);
}

void main()
{
	vec4 fragColor;
	mainImage(fragColor, gl_FragCoord.xy);
	gl_FragColor = fragColor;
}
