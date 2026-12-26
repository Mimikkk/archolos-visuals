// The shaders of zVisuals (Direct3D 9, shader model 3). This file is put into the DLL. A file System\zVisuals.hlsl replaces it, for experiments.

// x, y: size of one pixel of the texture that is read; z, w: direction of the blur
float4 Pixel : register(c0);
// shadows, clarity, sharpness, colors
float4 Amount : register(c1);
// glow, time, soft sky, shade in corners (0 without a depth map)
float4 More : register(c2);
// near, far, half width and half height of the view at distance 1
float4 View : register(c3);
// x: moonlight, for renderers that calculate the light themselves
float4 Extra : register(c4);
// sun or moon. Place on the screen, how strong its rays are, width of the screen / height
float4 SunPlace : register(c5);
// its color, and how much it colors the air
float4 SunColor : register(c6);
// the direction to it, seen from the camera, w: 1 = the sun is far below the horizon
float4 SunWay : register(c7);
// strength of the lamps, strength of the light that is thrown back, how many lamps
float4 Light : register(c8);
// place seen from the camera, range
float4 Lamp[12] : register(c9);
float4 LampColor[12] : register(c21);
// from what the camera sees to the world: three rows, w: place of the camera
float4 World[3] : register(c33);
// color of the sky, time in seconds
float4 Above : register(c36);
// morning mist, wet ground, distance of the one who talks (0 = nobody), height of the player's feet
float4 Weather : register(c37);
// strength of the water, where the fog of the game begins, where it is complete, height of the sea
float4 Sea : register(c38);
// strength of the clouds, rain, how far the wind has moved them, light of the sun or moon
float4 Clouds : register(c39);
// lightning, shadows of the clouds, rings of raindrops, 1 = outdoors
float4 Rain : register(c40);
// height of the sea and of the nearest lake, z: the barrier of Gothic I is in the sky
float4 Shore : register(c63);
// how much brighter caves and houses are, how much the air around lamps glows, how strong the haze over fires is, how far the eye gets used to the light
float4 Inside : register(c64);
// the first lamps throw shadows. x: how many of them, up to three, w: how strong
float4 Fires : register(c65);
sampler FireMap : register(s11);
// the glow of the air, half size
sampler Air : register(s10);
// from the world to the shadow maps: detailed and wide. x: strength
float4 ShadowNear[3] : register(c41);
float4 ShadowFar[3] : register(c44);
float4 ShadowSet : register(c47);
sampler NearMap : register(s6);
sampler FarMap : register(s7);
sampler PeopleMap : register(s8);
// distances before water was drawn, and the picture of that moment
sampler Ground : register(s4);
sampler Before : register(s5);
sampler Depth : register(s2);
sampler Corner : register(s3);
sampler Picture : register(s0);
sampler Soft : register(s1);

// the camera of the picture before: three rows, w: its place
float4 Earlier[3] : register(c67);
// x, y: how far this picture has been moved, in parts of the screen, z: how much of the pictures before stays, w: their view, width / height
float4 Steady : register(c70);
// x: with smoothing over time the noise is another one in each picture, and the mean of many has none left
float4 Frame : register(c71);
// one pixel: how bright the picture is, as an eye that needs a moment to get used to it
sampler Meter : register(s12);
// the grain of surfaces (art/detail.py)
sampler DetailMap : register(s5);

static const float3 kLight = float3(0.299, 0.587, 0.114);
// the picture of the game is made for the screen. Light can only be added and multiplied where twice as much is twice as bright
float3 Linear(float3 c) { return pow(max(c, 0), 2.2); }
float3 Screen(float3 c) { return pow(max(c, 0), 0.4545455); }
// noise that is even everywhere: neighbours are as different as possible
float Even(float2 pixel) { return frac(52.9829189 * frac(dot(pixel, float2(0.06711056, 0.00583715))) + Frame.x); }
float3 ToWorld(float3 p) { return float3(dot(World[0].xyz, p), dot(World[1].xyz, p), dot(World[2].xyz, p)); }
// 1 = night: the sky is dark, and not only because of the weather
float Night() { return min(1 - smoothstep(0.14, 0.34, max(Above.r, max(Above.g, Above.b))), SunWay.w); }
// 1 = the red hour before sunrise or after sunset
float Dusk() { return saturate((Above.r - Above.b * 1.25) * 7); }
// what the air between here and there looks like at last. The game has one very strong color for it: blue as paint by day, red as paint in the
// evening. Real haze is paler, and golden when the sun is low
// It is brighter and warmer where the sun stands, and cooler on the other side
float3 Haze(float3 way) {
  float l = dot(Above.rgb, kLight), dusk = Dusk();
  float3 sun = ToWorld(SunWay.xyz);
  float to = dot(way.xz, sun.xz) / max(length(way.xz) * length(sun.xz), 0.001) * 0.5 + 0.5;
  to *= to;
  float3 day = lerp(Above.rgb, l * float3(0.95, 1.0, 1.08), 0.40 * Clouds.y);
  day = lerp(day * 0.92, day + SunColor.rgb * l * 0.15 * saturate(Clouds.w) * (1 - Clouds.y), to);
  float3 evening = lerp(l * float3(0.86, 0.80, 1.06), l * float3(1.72, 1.00, 0.62), to);
  return lerp(lerp(day, evening, dusk * (1 - 0.6 * Clouds.y)), Above.rgb, Night());
}
// the sky without clouds: hazy at the horizon, deep above, and glowing where the sun goes down
float3 SkyIn(float3 way, float3 sun) {
  float l = dot(Above.rgb, kLight), dusk = Dusk(), y = saturate(way.y), to = saturate(dot(way, sun));
  float3 high = lerp(Above.rgb * float3(0.60, 0.76, 0.98), l * float3(0.72, 0.78, 1.22), dusk);
  float3 c = lerp(Haze(way), high, smoothstep(0.0, 0.62, y) * lerp(0.85, 1.0, dusk));
  // a pale rim above the horizon by day
  c += l * float3(0.30, 0.31, 0.29) * pow(1 - y, 5) * (1 - dusk) * 0.45;
  c += SunColor.rgb * l * (pow(to, 5) * lerp(0.16, 0.95, dusk) + pow(to, 40) * lerp(0.35, 0.8, dusk)) * lerp(1, pow(1 - y, 2), dusk) * (1 - 0.8 * Clouds.y);
  return c;
}

void VS(float4 p : POSITION, float2 t : TEXCOORD0, out float4 op : POSITION, out float2 ot : TEXCOORD0) { op = p; ot = t; }

// a quarter of the size. Alpha: what is bright enough to glow
float4 PS_Small(float2 t : TEXCOORD0) : COLOR {
  float3 c = tex2D(Picture, t + Pixel.xy * float2(-1, -1)).rgb + tex2D(Picture, t + Pixel.xy * float2(1, -1)).rgb
           + tex2D(Picture, t + Pixel.xy * float2(-1, 1)).rgb + tex2D(Picture, t + Pixel.xy * float2(1, 1)).rgb;
  c *= 0.25;
  return float4(c, saturate((max(c.r, max(c.g, c.b)) - 0.60) * 2.2));
}

float4 PS_Blur(float2 t : TEXCOORD0) : COLOR {
  static const float w[5] = { 0.1964826, 0.2969069, 0.0944704, 0.0103814, 0.0 };
  static const float o[5] = { 0.0, 1.4117647, 3.2941176, 5.1764706, 0.0 };
  float2 d = Pixel.xy * Pixel.zw;
  float4 c = tex2D(Picture, t) * w[0];
  for (int i = 1; i < 4; i++) c += (tex2D(Picture, t + d * o[i]) + tex2D(Picture, t - d * o[i])) * w[i];
  return c;
}

// distance in cm. The sky has none: it is drawn without depth
float Far(float d) { return View.x * View.y / max(View.y - d * (View.y - View.x), 0.0001); }
float Raw(float2 t) { return tex2Dlod(Depth, float4(t, 0, 0)).r; }
// exactly 1: mountains in the distance come very close to it
bool Sky(float d) { return d >= 0.9999998; }
float3 Place(float2 t, float z) { return float3((t.x * 2 - 1) * View.z, (1 - t.y * 2) * View.w, 1) * z; }

float3 FromWorld(float3 w) { return World[0].xyz * w.x + World[1].xyz * w.y + World[2].xyz * w.z; }
float2 OnScreen(float3 p) { return float2(p.x / (p.z * View.z) * 0.5 + 0.5, 0.5 - p.y / (p.z * View.w) * 0.5); }
// 1 = nothing in the way, 0 = only fog. What the shader adds to a thing has to vanish in it as well
float Clear(float z) { float c = 1 - saturate((z - Sea.y) / (Sea.z - Sea.y)); return c * c; }
float Behind(float2 t) { return tex2Dlod(Ground, float4(t, 0, 0)).r; }

// floor() is a little inexact here, so the usual trick with a sine would give two pixels of one cell different numbers
float Hash(float2 p) {
  float3 q = frac(p.xyx * 0.1031);
  q += dot(q, q.yzx + 33.33);
  return frac((q.x + q.y) * q.z);
}
float Noise(float2 p) {
  float2 i = floor(p), f = frac(p);
  f = f * f * (3 - 2 * f);
  return lerp(lerp(Hash(i), Hash(i + float2(1, 0)), f.x), lerp(Hash(i + float2(0, 1)), Hash(i + 1), f.x), f.y);
}

// rings of raindrops: slope
float2 Rings(float2 w) {
  float2 sum = 0;
  for (int i = 0; i < 2; i++) {
    float2 q = w / 46 + i * 17.7, cell = floor(q);
    float h = Hash(cell + 3.3), run = Above.w * (0.9 + 0.3 * h) + h * 9, age = frac(run), k = floor(run);
    float2 at = float2(Hash(cell + k * 1.7), Hash(cell + k * 2.3 + 9.1)) * 0.5 + 0.25, d = frac(q) - at;
    float l = length(d), r = l - age * 0.24;
    sum += d / max(l, 0.01) * sin(r * 70) * saturate(1 - abs(r) * 14) * (1 - age) * step(0.35, h);
  }
  return sum;
}

// follows a ray over the screen until it goes behind something. rgb: what it meets, a: how sure that is. A ray that leaves the picture
// brings the color of the place where it left, with a = 0, or -1 if that is the sky
float4 Mirror(float3 p, float3 way, float start) {
  float step = start, z = 0, low = start * start / 10;
  float3 at = p + way * start;
  float found = 0;
  float2 t = 0, last = 0.5;
  for (int i = 0; i < 26; i++) {
    if (found < 0.5) {
      t = OnScreen(at);
      if (at.z > 5 && all(t > 0) && all(t < 1)) {
        z = Behind(t);
        last = t;
        float deep = at.z - z;
        // the bottom of the sea is lower than the water, so it cannot be in the mirror. Neither can the second sea below the waves
        if (deep > 0 && deep < step * 1.6 + 25 && ToWorld(Place(t, z) - p).y > low) found = 1;
      }
      if (found < 0.5) { step *= 1.24; at += way * step; }
    }
  }
  if (found < 0.5) {
    float far_ = Behind(last);
    if (Far(Raw(last)) < far_ - 2) return float4(0, 0, 0, -1);
    // what lies lower than the start, like the bottom of the sea, cannot be in the mirror
    bool sky = far_ > 900000 || ToWorld(Place(last, far_) - p).y < low;
    return float4(tex2Dlod(Picture, float4(last, 0, 0)).rgb, sky ? -1 : 0);
  }
  // closer
  for (int j = 0; j < 5; j++) {
    step *= 0.5;
    float2 q = OnScreen(at);
    at += way * (at.z > Behind(q) ? -step : step);
  }
  t = OnScreen(at);
  // the ray only passed behind it, or it is so far away that the fog has the color of the sky
  z = Behind(t);
  // Or water covers that place, and its color would be the one of the water
  if (z > min(View.y * 0.45, Sea.z * 0.8) || Far(Raw(t)) < z - 2 || abs(at.z - z) > z * 0.12 + 30 || ToWorld(Place(t, z) - p).y < low) return float4(0, 0, 0, -1);
  float2 rim = smoothstep(0, 0.12, t) * smoothstep(0, 0.12, 1 - t);
  return float4(tex2Dlod(Picture, float4(t, 0, 0)).rgb, rim.x * rim.y * saturate(way.z * 2 + 1.2));
}

// the surface at a place, from the nearer neighbour on each side, so that edges do not bend it
float3 Surface(float2 t, float2 px, float z, float3 p) {
  float zl = Far(Raw(t - float2(px.x, 0))), zr = Far(Raw(t + float2(px.x, 0))), zu = Far(Raw(t - float2(0, px.y))), zd = Far(Raw(t + float2(0, px.y)));
  float3 dx = abs(zr - z) < abs(z - zl) ? Place(t + float2(px.x, 0), zr) - p : p - Place(t - float2(px.x, 0), zl);
  float3 dy = abs(zd - z) < abs(z - zu) ? Place(t + float2(0, px.y), zd) - p : p - Place(t - float2(0, px.y), zu);
  float3 n = normalize(cross(dx, dy));
  return dot(n, p) > 0 ? -n : n;
}

// half size: color, a: distance. The shade in corners looks at 24 places, and small ones close to each other are read much faster
float4 PS_Half(float2 t : TEXCOORD0) : COLOR { float d = Raw(t); return float4(tex2Dlod(Picture, float4(t, 0, 0)).rgb, Sky(d) ? 60000 : min(Far(d), 60000)); }

// Half size, smoothed afterwards. Alpha: how much light reaches a place, in two sizes: close, where things stand on the ground (contact
// shadow), and wide, in corners and under tables (ambient occlusion). Color: light that the surroundings throw back (global illumination)
float4 PS_Corner(float2 t : TEXCOORD0) : COLOR {
  float d = Raw(t), z = Far(d);
  // the sky, and what the fog hides
  [branch] if (Sky(d) || saturate(1.6 - z / 6000) * Clear(z) <= 0.002) return float4(0, 0, 0, 1);
  float3 p = Place(t, z), n = Surface(t, Pixel.xy, z, p);
  float2 flat_ = float2(View.w / View.z, 1);
  float turn = Even(t / Pixel.xy) * 6.2831853;
  float close = 0, wide = 0;
  float3 back = 0;
  for (int i = 0; i < 10; i++) {
    float s, c;
    sincos(turn + i * 2.3999632, s, c);
    // 30 cm around the place
    float2 q = t + float2(c, s) * flat_ * min(30 / (z * View.w * 2), 0.06) * ((i + 0.7) / 10);
    float3 v = Place(q, tex2Dlod(Picture, float4(q, 0, 0)).a) - p;
    float l = max(length(v), 0.01);
    close += saturate(dot(v, n) / l - 0.08 - 0.4 / l) * saturate(1.4 - l / 32);
  }
  for (int j = 0; j < 14; j++) {
    float s, c;
    sincos(turn + 1.3 + j * 2.3999632, s, c);
    // up to three meters
    float r = sqrt((j + 0.6) / 14);
    float2 q = t + float2(c, s) * flat_ * min(300 / (z * View.w * 2), 0.28) * r * r;
    float4 there = tex2Dlod(Picture, float4(q, 0, 0));
    float3 v = Place(q, there.a) - p;
    float l = max(length(v), 0.01);
    float facing = saturate(dot(v, n) / l - 0.06);
    wide += facing * saturate(1.25 - l / 130);
    // what is seen from here sends its color
    back += there.a > 59000 ? 0 : there.rgb * there.rgb * facing * saturate(1.15 - l / 340);
  }
  // far away the fog takes over
  float seen = saturate(1.6 - z / 6000) * Clear(z);
  float shade = (1 - saturate(close / 10 * 3.9) * 0.88) * (1 - saturate(wide / 14 * 2.2) * 0.65);
  return float4(back / 14 * 3.2 * seen, lerp(1, shade, seen));
}

// smooths along one direction, but not across edges
float4 PS_CornerBlur(float2 t : TEXCOORD0) : COLOR {
  float4 sum = tex2D(Picture, t);
  float d = Raw(t), z = Far(d), all = 1;
  if (Sky(d)) return sum;
  for (int i = -4; i <= 4; i++) {
    float2 q = t + Pixel.xy * Pixel.zw * i;
    float w = i == 0 ? 0 : exp(-i * i / 10.0) * saturate(1 - abs(Far(Raw(q)) - z) / (8 + z * 0.035));
    sum += tex2Dlod(Picture, float4(q, 0, 0)) * w;
    all += w;
  }
  return sum / all;
}

// Shadows of fires: from each place towards the fire, over the picture. Whoever sits in between is in the way
float FireLit(float3 p, float4 lamp, float turn) {
  float3 to = lamp.xyz - p;
  float l = length(to), dark = 0, thick = 45 + l * 0.02;
  // the fire itself, its wood and its stones throw none
  float stop = 1 - min(62 / max(l, 1), 0.8);
  for (int j = 0; j < 20; j++) {
    // close steps near the place, wide ones near the fire
    float s = (j + turn) / 20;
    float3 q = p + to * (s * s * stop);
    float2 g = OnScreen(float3(q.xy, max(q.z, 1)));
    float behind = q.z - tex2Dlod(Picture, float4(saturate(g), 0, 0)).a;
    dark = max(dark, step(1.2 + q.z * 0.004, behind) * step(behind, thick));
  }
  return 1 - dark * step(l, lamp.w * 1.15) * step(40, l);
}
float4 PS_Fire(float2 t : TEXCOORD0) : COLOR {
  float d = Raw(t), z = Far(d);
  float3 p = Place(t, z), n = Surface(t, Pixel.xy, z, p);
  float turn = Even(t / Pixel.xy);
  p += n * (1.5 + z * 0.004);
  float3 lit = 1;
  [branch] if (z < 3500) {
    lit.x = FireLit(p, Lamp[0], turn);
    [branch] if (Fires.x > 1) lit.y = FireLit(p, Lamp[1], turn);
    [branch] if (Fires.x > 2) lit.z = FireLit(p, Lamp[2], turn);
  }
  return float4(lit, 1);
}

// Smoothing over time. Each picture is moved by a part of a pixel, and what the pictures before have seen of the same place is added: edges,
// leaves and thin grass get as smooth as with many samples, and the noise of shadows and beams goes away.
// Sampler 1: the pictures so far, alpha: how far away
float3 ToYcc(float3 c) { return float3(dot(c, float3(0.25, 0.5, 0.25)), dot(c, float3(0.5, 0, -0.5)), dot(c, float3(-0.25, 0.5, -0.25))); }
float3 FromYcc(float3 c) { return float3(c.x + c.y - c.z, c.x + c.z, c.x - c.y - c.z); }
// Catmull-Rom with five readings: stays sharp where a simple mix would get blurrier with every picture
float3 SharpHistory(float2 t) {
  float2 size = 1 / Pixel.xy, at = t * size, mid = floor(at - 0.5) + 0.5, f = at - mid;
  float2 w0 = f * (-0.5 + f * (1 - 0.5 * f)), w1 = 1 + f * f * (-2.5 + 1.5 * f), w2 = f * (0.5 + f * (2 - 1.5 * f)), w3 = f * f * (-0.5 + 0.5 * f), w12 = w1 + w2;
  float2 a = (mid - 1) * Pixel.xy, b = (mid + w2 / w12) * Pixel.xy, c = (mid + 2) * Pixel.xy;
  float4 sum = float4(tex2Dlod(Soft, float4(b.x, a.y, 0, 0)).rgb, 1) * w12.x * w0.y + float4(tex2Dlod(Soft, float4(a.x, b.y, 0, 0)).rgb, 1) * w0.x * w12.y
    + float4(tex2Dlod(Soft, float4(b, 0, 0)).rgb, 1) * w12.x * w12.y + float4(tex2Dlod(Soft, float4(c.x, b.y, 0, 0)).rgb, 1) * w3.x * w12.y + float4(tex2Dlod(Soft, float4(b.x, c.y, 0, 0)).rgb, 1) * w12.x * w3.y;
  return max(sum.rgb / sum.a, 0);
}
float4 PS_Steady(float2 t : TEXCOORD0) : COLOR {
  float3 now = tex2Dlod(Picture, float4(t, 0, 0)).rgb, m = ToYcc(now), lo = m, hi = m, mean = m, square = m * m;
  // the nearest place around decides where it was: edges of things move with the thing
  float d = Raw(t), nearest = d, farthest = d;
  float2 from = t;
  for (int y = -1; y <= 1; y++) for (int x = -1; x <= 1; x++) if (x != 0 || y != 0) {
    float2 q = t + float2(x, y) * Pixel.xy;
    float3 c = ToYcc(tex2Dlod(Picture, float4(q, 0, 0)).rgb);
    mean += c; square += c * c;
    float e = Raw(q);
    farthest = max(farthest, e);
    if (e < nearest) { nearest = e; from = q; }
  }
  float z = Sky(nearest) ? 1e6 : Far(nearest);
  float4 keep = float4(now, min(z, 60000));
  [branch] if (Steady.z <= 0) return keep;
  // where was it in the picture before?
  float3 w = ToWorld(Place(from - Steady.xy, z)) + float3(World[0].w - Earlier[0].w, World[1].w - Earlier[1].w, World[2].w - Earlier[2].w);
  float3 p = Earlier[0].xyz * w.x + Earlier[1].xyz * w.y + Earlier[2].xyz * w.z;
  // what the pictures before never saw: the mean of its surrounding, or a stripe of noise would run along the edges
  float4 fresh = float4(lerp(now, max(FromYcc(mean / 9), 0), 0.6), keep.a);
  // leaves and grass sway: what they looked like a moment ago is still right
  float plants = saturate((Far(farthest) - Far(nearest)) / (Far(nearest) * 0.05 + 12) - 0.3) * (Sky(nearest) ? 0 : 1);
  float2 was = t + OnScreen(p) - (from - Steady.xy);
  [branch] if (p.z < 1 || any(was < 0) || any(was > 1)) return fresh;
  float4 there = tex2Dlod(Soft, float4(was, 0, 0));
  float3 old = ToYcc(SharpHistory(was));
  // only colors that are possible here now: otherwise whoever walks away would leave a shadow behind
  mean /= 9;
  float3 wide = sqrt(max(square / 9 - mean * mean, 0)) * (1 + 0.5 * plants) + 0.002;
  float3 off = old - mean, part = abs(off) / wide;
  float most = max(part.x, max(part.y, part.z));
  if (most > 1) old = mean + off / most;
  // something else was there before
  float same = saturate(1.25 - abs(there.a - min(p.z, 60000)) / (min(p.z, 60000) * 0.06 + 25));
  float move = length((was - t) / Pixel.xy);
  float stay = Steady.z * lerp(lerp(0.25, 0.60, max(plants, 1 - saturate(move / 6))), 1, same) * lerp(1, 0.80, saturate(move / 20)) * lerp(1, 0.55, saturate((move - 30) / 90)) * lerp(1, 0.93, saturate(most - 1));
  // bright single pixels must not win
  float a = stay / (1 + old.x), b = (1 - stay) / (1 + m.x);
  return float4(max(FromYcc((old * a + m * b) / (a + b)), 0), keep.a);
}

// Edges: along an edge the picture is mixed with the neighbour on the side that differs more (after FXAA by Timothy Lottes)
float Lum(float2 t) { return dot(tex2Dlod(Picture, float4(t, 0, 0)).rgb, kLight); }
float4 PS_Edges(float2 t : TEXCOORD0) : COLOR {
  float2 px = Pixel.xy;
  float3 middle = tex2D(Picture, t).rgb;
  float m = dot(middle, kLight);
  float n = Lum(t - float2(0, px.y)), s = Lum(t + float2(0, px.y)), w = Lum(t - float2(px.x, 0)), e = Lum(t + float2(px.x, 0));
  float hi = max(m, max(max(n, s), max(w, e))), lo = min(m, min(min(n, s), min(w, e))), range = hi - lo;
  if (range < max(0.024, hi * 0.11)) return float4(middle, 1);
  float nw = Lum(t - px), se = Lum(t + px), ne = Lum(t + float2(px.x, -px.y)), sw = Lum(t + float2(-px.x, px.y));
  bool flat_ = abs(nw + sw - 2 * w) + 2 * abs(n + s - 2 * m) + abs(ne + se - 2 * e) >= abs(nw + ne - 2 * n) + 2 * abs(w + e - 2 * m) + abs(sw + se - 2 * s);
  float one = flat_ ? n : w, two = flat_ ? s : e, step = flat_ ? px.y : px.x;
  float g1 = abs(one - m), g2 = abs(two - m), g = max(g1, g2) * 0.25, side;
  if (g1 >= g2) { step = -step; side = (one + m) * 0.5; } else side = (two + m) * 0.5;
  float2 start = t + (flat_ ? float2(0, step * 0.5) : float2(step * 0.5, 0)), along = flat_ ? float2(px.x, 0) : float2(0, px.y);
  // to both ends of the edge
  float2 a = start, b = start;
  float da = 0, db = 0;
  bool ea = false, eb = false;
  static const float stride[8] = { 1, 1, 1.5, 2, 2, 3, 4, 8 };
  for (int i = 0; i < 8; i++) {
    if (!ea) { a -= along * stride[i]; da = Lum(a) - side; ea = abs(da) >= g; }
    if (!eb) { b += along * stride[i]; db = Lum(b) - side; eb = abs(db) >= g; }
  }
  float la = flat_ ? t.x - a.x : t.y - a.y, lb = flat_ ? b.x - t.x : b.y - t.y;
  bool nearA = la < lb;
  float shift = ((nearA ? da : db) < 0) != (m - side < 0) ? 0.5 - min(la, lb) / (la + lb) : 0;
  // single pixels and thin things
  float around = abs((2 * (n + s + w + e) + nw + ne + sw + se) / 12 - m) / range;
  around = smoothstep(0, 1, saturate(around));
  shift = max(shift, around * around * 0.65);
  return float4(tex2D(Picture, t + (flat_ ? float2(0, step) : float2(step, 0)) * shift).rgb, 1);
}

// the sky alone, softened: only neighbours that are sky as well count
float3 SoftSky(float2 t, float3 c) {
  float3 sum = c;
  float all = 1;
  for (int i = 1; i < 16; i++) {
    float s, k;
    sincos(i * 2.3999632, s, k);
    float2 q = t + float2(k, s) * sqrt(i / 16.0) * Pixel.xy * 11;
    float w = Sky(Raw(q)) ? 1 : 0;
    sum += tex2Dlod(Picture, float4(q, 0, 0)).rgb * w;
    all += w;
  }
  return sum / all;
}

// Clouds: a ray through a layer of air. The noise says where it is thick, and a second look towards the sun how much light gets there
// The same kind of noise, made once and read from then on. r: noise, g: noise 17 cells further, for the layer above
#ifdef VERTEX
sampler NoiseMap : register(s0);
#else
sampler NoiseMap : register(s9);
#endif
float4 PS_NoiseMap(float2 t : TEXCOORD0) : COLOR {
  float2 cell = floor(t * 256);
  return float4(Hash(cell), Hash(fmod(cell + 17, 256)), 0, 1);
}
float2 Noises(float2 p) {
  float2 i = floor(p), f = p - i;
  return tex2Dlod(NoiseMap, float4((i + f * f * (3 - 2 * f) + 0.5) / 256, 0, 0)).rg;
}
float Noise3(float2 p, float y) {
  float i = floor(y), f = y - i;
  float2 two = Noises(p + i * 17);
  return lerp(two.x, two.y, f * f * (3 - 2 * f));
}
// heaps: round above, sharp folds between them
float Heap(float2 p, float y) { float n = Noise3(p, y) * 2 - 1; return 1 - abs(n); }
// at: where the finest folds are read. The same for a whole look, or they would turn into streaks
float Thick(float2 p, float h, float cover, uniform bool fine, float2 at) {
  // flat below, round above
  float need = cover + h * h * 0.34 + 0.12 * saturate(0.10 - h) / 0.10, d = Noises(p).x * 0.56;
  // even with everything that the finer layers could add there is no cloud here
  [branch] if (d + 0.44 <= need) return 0;
  float y = h * 0.55;
  d += Heap(p * 2.3 + 7.1, y * 2.3) * 0.22;
  [branch] if (d + 0.22 <= need) return 0;
  d += Heap(p * 5.3 + 3.7, y * 5.3) * 0.12;
  // the finest folds only fray the edges. Bent by noise, or they would be rings
  if (fine) {
    at += (Noises(at * 4.3) - 0.5) * 0.09;
    d += 0.055 - (0.10 - Noise3(at * 11.9 + 1.3, h * 1.6) * 0.13 - Noise3(at * 27.0 + 5.9, h * 2.4) * 0.07) * (1 - saturate((d - need) * 4));
  }
  else d += 0.055;
  return saturate((d - need) * 5.5);
}
// the clouds in one direction. rgb: their light, already as strong as they cover, a: how much they cover
float4 CloudIn(float3 way, float turn) {
  if (way.y < 0.012) return 0;
  float3 sun = normalize(ToWorld(SunWay.xyz) + float3(0, 0.0001, 0));
  // the sky changes slowly: more clouds here, fewer there
  float2 wind = float2(Clouds.z, Clouds.z * 0.45);
  float2 base = World[0].w * float2(1, 0) / 52000 + World[2].w * float2(0, 1) / 52000 + wind;
  float through = 1, light = 0, all = 0;
  float2 slant = way.xz / (way.y + 0.20), to = sun.xz / (max(sun.y, 0) + 0.25);
  for (int i = 0; i < 20; i++) {
    float h = (i + turn) / 20;
    float2 p = base + slant * (1.05 + h * 0.30);
    float cover = lerp(lerp(0.66, 0.44, Noises(p * 0.21 + 11).x), 0.26, Clouds.y);
    float d = Thick(p, h, cover, true, base + slant * 1.2);
    [branch] if (d > 0.002) {
      // how much cloud lies towards the sun. Light that has been thrown about inside gets much further than light that goes straight
      float dark = Thick(p + to * 0.05, h + 0.10, cover, false, p) * 0.8 + Thick(p + to * 0.16, h + 0.26, cover, false, p) * 1.2;
      float lit = (exp(-dark * 1.9) * 0.72 + exp(-dark * 0.45) * 0.28) * (0.45 + 0.55 * h) * (1 - 0.35 * exp(-d * 3)) + 0.05;
      float a = 1 - exp(-d * 0.62);
      // the undersides are not even
      lit *= lerp(1, lerp(0.72, 1.18, Noises(p * 3.1 + 2.2).x), 1 - h);
      light += through * a * lit;
      all += through * a;
      through *= 1 - a;
    }
    // nothing behind it can be seen any more
    [branch] if (through < 0.02) break;
  }
  if (all < 0.003) return 0;
  light /= all;
  float day = max(Above.r, max(Above.g, Above.b)), towards = saturate(dot(way, sun));
  // edges near the sun glow: thin cloud sends the light on
  float rim = (pow(towards, 6) * 0.40 + pow(towards, 60) * 0.9) * through * Clouds.w;
  float3 bright = SunColor.rgb * Clouds.w * lerp(1.45, 0.60, Clouds.y) * (0.30 + 0.70 * saturate(day * 1.5));
  float dusk = Dusk();
  bright = max(bright, SunColor.rgb * day * 0.75 * dusk);
  float3 shade = lerp(lerp(Above.rgb, day.xxx, 0.72), day * float3(0.62, 0.58, 0.80), dusk * 0.8) * lerp(0.60, 0.48, Clouds.y) + 0.012;
  float3 c = shade + bright * (light * lerp(0.95, 0.35, Clouds.y) + rim);
  // lightning inside of them
  c += float3(0.75, 0.82, 1.0) * Rain.x * (0.25 + 0.9 * light) * smoothstep(0.35, 0.75, Noise(base * 1.7 + slant * 0.8 + floor(Clouds.z * 40)));
  // far away the air between here and there takes over, and at last there is only the sky
  c = lerp(Haze(way) * 1.04, c, smoothstep(0.02, 0.26, way.y) * 0.9 + 0.1);
  float a2 = all * smoothstep(0.012, 0.10, way.y) * Clouds.x;
  // never as bright as the sun itself
  c = c / (1 + max(max(c.r, max(c.g, c.b)) - 0.80, 0));
  return float4(c * a2, a2);
}
// how much of a place is only fog, and shows what is behind it: the sky with its clouds. Otherwise trees and rocks in the distance would be
// cut out of the clouds
float FogOver(float z) { return smoothstep(0.88, 1.0, saturate((z - Sea.y) / max(Sea.z - Sea.y, 1))); }
// The fog of the game hides everything in the end, and mountains become plates of one color. A little of them is always left
float FogKept(float z, float from, float to) { return saturate((z - from) / max(to - from, 1)) * lerp(0.60, 1, smoothstep(1.0, 1.9, z / max(to, 1))); }
float4 PS_Cloud(float2 t : TEXCOORD0) : COLOR {
  float d = Raw(t);
  [branch] if (!Sky(d) && !Sky(Raw(t + Pixel.xy * 2)) && !Sky(Raw(t - Pixel.xy * 2))) return 0;
  return CloudIn(normalize(ToWorld(Place(t, 1))), Even(t / Pixel.xy));
}

// one star at most in each cell of a net over the sky
float3 Stars(float3 way) {
  float3 sum = 0;
  for (int i = 0; i < 2; i++) {
    float2 g = way.xz / (1 + max(way.y, 0)) * (i == 0 ? 46 : 105) + i * 37.3, cell = floor(g);
    float h = Hash(cell + 0.5), k = Hash(cell + 19.7), m = Hash(cell + 71.3);
    float d = length(frac(g) - 0.5 - (float2(k, m) - 0.5) * 0.7);
    // few bright ones, many faint ones
    float size = i == 0 ? 0.055 + 0.03 * k : 0.095, light = (i == 0 ? 0.35 + 0.75 * m * m : 0.10 + 0.30 * m * m) * step(i == 0 ? 0.80 : 0.72, h);
    light *= 0.85 + 0.15 * sin(Above.w * (1.5 + 3 * k) + m * 40);
    float3 tint = lerp(float3(1.0, 0.86, 0.70), float3(0.72, 0.84, 1.0), Hash(cell + 5.1));
    sum += tint * light * (saturate(1 - d / size) + 0.20 * pow(saturate(1 - d / (size * 3.2)), 2));
  }
  return sum;
}

// how much of the sun a cloud takes away from a place in the world
float CloudShade(float3 w) {
  float3 sun = normalize(ToWorld(SunWay.xyz) + float3(0, 0.0001, 0));
  if (sun.y < 0.04) return 0;
  float2 p = w.xz / 52000 + float2(Clouds.z, Clouds.z * 0.45) + sun.xz / (sun.y + 0.20) * 1.15;
  float cover = lerp(lerp(0.66, 0.44, Noises(p * 0.21 + 11).x), 0.26, Clouds.y);
  return 0.65 * smoothstep(0.25, 0.75, Thick(p, 0.16, cover, false, p));
}

// the world seen from the sun. Vertex shader: place of the thing, then the map
float4 ThingPlace[3] : register(c50);
float4 ToMap[3] : register(c54);
void VS_Shadow(float4 p : POSITION, float3 u : TEXCOORD0, out float4 o : POSITION, out float3 t : TEXCOORD0) {
  float4 w = float4(dot(ThingPlace[0], p), dot(ThingPlace[1], p), dot(ThingPlace[2], p), 1);
  o = float4(dot(ToMap[0], w), dot(ToMap[1], w), dot(ToMap[2], w), 1);
  t = u;
}
float4 PS_Shadow(float3 t : TEXCOORD0) : COLOR {
  // leaves let light through. Where exactly their texture has holes is not known, but nobody can tell from a shadow
  if (t.z > 0.5) clip(Noise(t.xy * 23) * 0.6 + Noise(t.xy * 57) * 0.4 - 0.47);
  return 0;
}

// The wind. Gusts travel over the land with 6 m each second, and between them it is almost calm. Trees, bushes and grass ask the same function
static const float2 kWind = float2(0.85, 0.53);
float Gust(float2 at) {
  float g = Noises((at - kWind * Above.w * 600) / float2(1500, 1900)).x;
  return lerp(0.28, 1.25, smoothstep(0.28, 0.74, g)) * (1 + 0.7 * Clouds.y);
}

// Grass: two crossed cards for each tuft. x: how far it reaches, y: how high it is
float4 GrassSet : register(c48);
// people and animals, then things that lie there: place, radius
float4 Feet[24] : register(c100);
// the light of this hour where the world has none and where it has all
#ifdef VERTEX
float4 GrassLight[2] : register(c124);
#else
float4 GrassLight[2] : register(c84);
#endif
void VS_Grass(float4 root : POSITION, float4 pack : COLOR1, float4 tone : COLOR0, out float4 o : POSITION, out float4 t : TEXCOORD0, out float4 c : TEXCOORD1) {
  float3 eye = float3(World[0].w, World[1].w, World[2].w);
  // see GrassCorner in Grass.cpp. The corners go around the card: bottom left, top left, top right, bottom right
  float code = floor(pack.b * 255 + 0.5), kind = floor(code / 4), corner = code - kind * 4, angle = pack.r * 6.2831853;
  float3 k = float3(corner < 1.5 ? -1 : 1, corner > 0.5 && corner < 2.5 ? 1 : 0, pack.g);
  float chance = frac(k.z * 13.7);
  // the farther, the fewer: each tuft has its own distance where it sinks into the ground
  float away = length(root.xyz - eye), small = saturate((1 - away / (GrassSet.x * (chance > 0.52 ? 0.48 + 1.08 * (chance - 0.52) : 0.32 + 0.45 * chance))) * 4);
  // meadows are not even: high here, low there
  float2 q = root.xz / 520;
  float patch_ = 0.5 + 0.5 * sin(q.x + 1.7 * sin(q.y * 0.7)) * sin(q.y * 1.3 + 1.1 * sin(q.x * 0.9));
  float high = (kind == 1 ? 72 : kind == 2 ? 50 : kind == 3 ? 58 : kind == 4 ? 84 : kind == 5 ? 60 : kind == 6 ? 56 : kind == 7 ? 98 : 50) * (kind > 3.5 ? lerp(0.45, 1.25, k.z) : lerp(0.48, 1.30, k.z)) * lerp(0.60, 1.25, patch_) * GrassSet.y * small, wide = high * 0.56;
  float s, co;
  sincos(angle, s, co);
  float3 w = root.xyz + float3(co, 0, s) * k.x * wide;
  // the wind runs over it in waves, and gusts come and go
  float gust = Gust(root.xz);
  float wave = (sin(Above.w * 1.7 + root.x / 210 + root.z / 330) * 0.6 + sin(Above.w * 3.9 + root.x / 90 + k.z * 6) * 0.22) * gust;
  float2 lean = kWind * (wave * 0.20 + 0.42 * gust - 0.08) + (float2(k.z, frac(k.z * 5.7)) - 0.5) * 0.35;
  // whoever walks through it treads it down and to the side
  float flat_ = 0;
  for (int i = 0; i < 24; i++) {
    float2 d = root.xz - Feet[i].xz;
    float l = length(d), near = Feet[i].w > 1 ? saturate(1 - l / Feet[i].w) * step(abs(root.y - Feet[i].y), 120) : 0;
    lean += d / max(l, 1) * near * 1.1;
    flat_ = max(flat_, near);
  }
  high *= 1 - 0.72 * flat_;
  w.xz += lean * high * k.y * k.y;
  w.y += high * k.y * (1 - 0.18 * dot(lean, lean)) - 2;
  float3 p = FromWorld(w - eye);
  float A = View.y / (View.y - View.x);
  // one that has sunk is not drawn
  o = small <= 0 || FromWorld(root.xyz - eye).z < 5 ? float4(0, 0, -2, 1) : float4(p.x / View.z, p.y / View.w, p.z * A - View.x * A, p.z);
  // two rows of four pictures
  float row = kind > 3.5 ? 1 : 0;
  t = float4((kind - row * 4 + lerp(0.012, 0.988, k.x * 0.5 + 0.5)) / 4, (row + 1 - k.y * 0.985) * 0.5, k.y, p.z);
  // the tone of the ground, not its darkness: a picture of grass is dark because it shows the shade between the blades
  float3 ground = max(tone.rgb, 0.02);
  float l = dot(ground, kLight);
  c.rgb = pow(ground / l, 0.55) * lerp(0.95, 1.45, saturate(l * 2)) * lerp(GrassLight[0].rgb, GrassLight[1].rgb, tone.a) * lerp(0.86, 1.14, frac(k.z * 7.7))
    * lerp(float3(1.09, 0.98, 0.80), float3(0.88, 1.0, 0.94), 0.5 + 0.5 * sin(root.x / 310 + 1.3 * sin(root.z / 270)) * sin(root.z / 350));
  // plants have a color of their own, and some of them are dying
  if (kind > 3.5) c.rgb *= lerp(float3(0.80, 0.72, 0.74), float3(0.78, 0.60, 0.46), step(0.90, frac(k.z * 5.3))) * lerp(0.78, 1.12, frac(k.z * 3.1));
  c.a = pow(saturate(dot(normalize(p), SunWay.xyz)), 3);
}
float4 PS_Grass(float4 t : TEXCOORD0, float4 c : TEXCOORD1, float2 at : VPOS) : COLOR {
  float4 g = tex2D(Picture, t.xy);
  clip(g.a - lerp(0.42, lerp(0.22, 0.62, Even(at)), Frame.y));
  // light from behind shines through the thin upper half
  // ears: not too yellow
  if (g.r > g.g * 1.05) g.rgb = lerp(g.rgb, dot(g.rgb, kLight), 0.35);
  float3 color = g.rgb * c.rgb * lerp(0.50, 1.14, t.z) * (1 + 0.9 * c.a * t.z * SunColor.rgb * saturate(Clouds.w));
  color *= lerp(1, float3(0.82, 0.88, 1.0), Night());
  // the fog of the game
  color = lerp(color, Above.rgb, saturate((t.w - Sea.y) / max(Sea.z - Sea.y, 1)));
  return float4(color, 1);
}

// Stones and leaves on the ground, see LitterPoint in Litter.cpp
void VS_Litter(float4 at : POSITION, float4 turned : COLOR1, float4 what : COLOR2, float4 tone : COLOR0, out float4 o : POSITION, out float4 t : TEXCOORD0, out float4 c : TEXCOORD1, out float3 w : TEXCOORD2, out float3 n : TEXCOORD3) {
  float3 eye = float3(World[0].w, World[1].w, World[2].w);
  float away = length(at.xyz - eye);
  w = at.xyz;
  float3 p = FromWorld(w - eye);
  float A = View.y / (View.y - View.x);
  // (never leave out single corners: the triangle would reach over half of the screen)
  o = float4(p.x / View.z, p.y / View.w, p.z * A - View.x * A, p.z);
  n = turned.rgb * 2 - 1;
  // for a stone x is the height above the ground
  t = float4(what.b > 0.5 ? what.r * 2 - 1 : turned.a * 2 - 1, what.g * 2 - 1, what.b, away);
  // the sky lights what looks up, and the ground takes light away below
  c = float4(tone.rgb * lerp(GrassLight[0].rgb, GrassLight[1].rgb, tone.a) * (0.62 + 0.42 * n.y) * 1.25, what.a);
}
// Leaves on their way down. They fill a box around the camera that moves along without being seen, as the dust does. y: how much forest there is
void VS_Falling(float4 at : POSITION, float4 turned : COLOR1, float4 what : COLOR2, float4 tone : COLOR0, out float4 o : POSITION, out float4 t : TEXCOORD0, out float4 c : TEXCOORD1, out float3 w : TEXCOORD2, out float3 n : TEXCOORD3) {
  float3 eye = float3(World[0].w, World[1].w, World[2].w), box = float3(2400, 900, 2400);
  float time = Above.w, own = what.a, gust = 0.6 + 0.4 * sin(time * 0.37 + own * 6);
  // it swings from side to side while it falls, and the wind takes it along
  float swing = time * (1.6 + 1.2 * own) + own * 40;
  float3 drift = float3(time * 38 * gust + 34 * sin(swing), -time * (42 + 34 * own) + 9 * cos(swing * 2), time * 22 * gust + 30 * cos(swing * 0.8));
  w = eye + (frac(at.xyz + (drift - eye) / box) - 0.5) * box + float3(0, 60, 0);
  float a = swing * 1.3, b = sin(swing) * 0.9, s, co, sb, cb;
  sincos(a, s, co);
  sincos(b, sb, cb);
  float3 x = float3(co * cb, sb, s * cb), y = float3(-s, 0.3 * sb, co);
  float size = 3.4 + 2.2 * own;
  float2 k = what.rg * 2 - 1;
  float3 middle = FromWorld(w - eye);
  w += (x * k.x * 0.62 + y * k.y) * size;
  float3 p = FromWorld(w - eye);
  float A = View.y / (View.y - View.x), away = length(p);
  bool gone = turned.r > GrassSet.y || middle.z < 170 || length(middle) > 1150;
  o = gone ? float4(0, 0, -2, 1) : float4(p.x / View.z, p.y / View.w, p.z * A - View.x * A, p.z);
  n = normalize(cross(y, x));
  t = float4(k, 1, away);
  c = float4(lerp(dot(tone.rgb, kLight), tone.rgb, 0.65) * GrassLight[1].rgb * (0.75 + 0.35 * abs(n.y)) * 0.95, own);
}
float4 PS_Litter(float4 t : TEXCOORD0, float4 c : TEXCOORD1, float3 w : TEXCOORD2, float3 n : TEXCOORD3, float2 at : VPOS) : COLOR {
  // in the distance they dissolve, each at a place of its own. (Do not let them sink: under a bridge or an arch they would come out again)
  clip(saturate((GrassSet.x * (0.55 + 0.35 * c.a) - t.w) / 300 + 1) - lerp(0.5, Even(at) * 0.998, Frame.y) - 0.001);
  float3 color = c.rgb;
  // from three sides, or it would be drawn out on slopes
  float3 side = pow(abs(n), 3);
  side /= side.x + side.y + side.z;
  float4 g = tex2D(DetailMap, w.xz / 33 + c.a) * side.y + tex2D(DetailMap, w.zy / 33 + c.a) * side.x + tex2D(DetailMap, w.xy / 33 + c.a) * side.z;
  if (t.z > 0.5) {
    // the outline of a leaf with a stalk, and its veins
    float y = t.y * 0.5 + 0.5, wide = sin(saturate(y * 1.12 - 0.12) * 3.1415927) * lerp(0.95, 0.60, y) * (0.88 + 0.12 * sin(y * 40 + c.a * 9));
    clip(max(wide, y < 0.16 ? 0.07 : 0) - abs(t.x));
    color *= 1 - 0.35 * saturate(1 - abs(t.x) * 12) - 0.16 * saturate(1 - abs(frac(y * 5 - abs(t.x) * 1.4) - 0.5) * 9);
    color *= 0.75 + 0.5 * g.a;
  }
  else {
    float3 bent = normalize(n + float3(g.r - 0.5, 0, g.g - 0.5) * 1.1), sun = normalize(ToWorld(SunWay.xyz) + float3(0, 0.0001, 0));
    // dark where it goes into the ground
    color *= (0.40 + 1.2 * g.a) * (1 + (dot(bent, sun) - dot(n, sun)) * 0.8 * saturate(Clouds.w)) * lerp(0.50, 1, saturate(t.x * 0.5 + 0.5));
  }
  color = lerp(color, Above.rgb, saturate((t.w - Sea.y) / max(Sea.z - Sea.y, 1)));
  return float4(color, 1);
}

// w: 1 = what is dark stands out: beams on plaster
// how strong the pictures for near surfaces are, y: 1 = they lie in the world, 0 = on the thing, 2 = on the thing and along its grain
float4 Detail : register(c74);
// Many lamps of the game are almost pure red. Flames are golden. Light with some blue in it stays as it is
float3 Golden(float3 c) {
  float red = saturate((c.r - 3 * max(c.b, c.g * 0.45)) / max(c.r, 0.02) * 2.5);
  return float3(c.r * (1 - 0.10 * red), lerp(c.g, max(c.g, c.r * 0.52), red), lerp(c.b, max(c.b, c.r * 0.17), red));
}
// ================================================================ rock, see Rock.cpp
// Cliffs are drawn once more with a real shape. What they look like is not in any picture: upright ribs of different width with cracks
// between them, broken at different heights. Vertex and pixel shader ask the same function, so light and shape belong together
// x: size of a pixel at a distance of 1, y: strength, z: where it ends, w: 1 = grey for tests
float4 RockSet : register(c75);
float Hash1(float x) { return frac(sin(x * 12.9898 + 0.7) * 43758.5453); }
// high: 0 to 1, pit: 0 in cracks and below edges, own: a number for each rib, block: for each block
struct Stone { float high, pit, own, block; };
// noise in space: the same on all sides of a rock, and never drawn out
float InSpace(float3 w) { return Noise3(w.xz, w.y); }
// Broken faces. The noise without its round corners: flat pieces that meet in a crease, and nowhere a step
float Creased(float3 p) {
  float i = floor(p.y), f = p.y - i;
  float2 two = tex2Dlod(NoiseMap, float4((p.xz + i * 17 + 0.5) / 256, 0, 0)).rg;
  return lerp(two.x, two.y, f);
}
float Facets(float3 w) {
  float3 q = float3(dot(w, float3(0.80, 0.21, 0.56)), dot(w, float3(-0.17, 0.96, -0.23)), dot(w, float3(-0.58, 0.12, 0.81)));
  return Creased(q / float3(104, 63, 86)) * 0.70 + Creased(q.zxy / float3(37, 45, 31) + 9) * 0.30;
}
// where a crack runs: each has a way of its own, straight pieces that meet in corners
float Wander(float id, float tall) { return (Creased(float3(tall / 190 + id * 5.3, 7, id * 11.7)) - 0.5) * 100 + (Creased(float3(tall / 67 + id * 3.1, 21, id * 7.9)) - 0.5) * 30; }
// Upright ribs along one direction. u: the way along the wall, in cm
Stone Ribs(float u, float3 w, float seed, float2 rough, float soft, bool full) {
  Stone s;
  // the cracks run down a little crooked, and lean
  float tall = w.y;
  u += (rough.x - 0.5) * 14 + tall * 0.07;
  // groups of narrow and wide ribs
  float k = floor(u / 640), e0 = k * 640 + Wander(k + seed, tall), e1 = (k + 1) * 640 + Wander(k + 1 + seed, tall);
  if (u < e0) { k -= 1; e1 = e0; e0 = k * 640 + Wander(k + seed, tall); }
  else if (u > e1) { k += 1; e0 = e1; e1 = (k + 1) * 640 + Wander(k + 1 + seed, tall); }
  // one to four of them in a group: some are as wide as a house door, and others as four of them
  float q = k + seed * 3.7;
  float3 there = float3(step(0.30, Hash1(q + 0.11)), step(0.52, Hash1(q + 0.29)), step(0.38, Hash1(q + 0.53)));
  float3 cut = k * 640 + float3(110 + 130 * Hash1(q), 280 + 110 * Hash1(q + 0.37), 455 + 90 * Hash1(q + 0.71)) + float3(Wander(q + 0.21, tall), Wander(q + 0.47, tall), Wander(q + 0.83, tall)) * 0.8;
  float2 rib = float2(e0, e1), id = float2(k + seed, k + 1 + seed);
  float which = 0, f = u;
  if (there.x > 0.5) { if (u >= cut.x) { rib.x = cut.x; id.x = q + 0.21; which = 1; } else if (cut.x < rib.y) { rib.y = cut.x; id.y = q + 0.21; } }
  if (there.y > 0.5) { if (u >= cut.y) { rib.x = cut.y; id.x = q + 0.47; which = 2; } else if (cut.y < rib.y) { rib.y = cut.y; id.y = q + 0.47; } }
  if (there.z > 0.5) { if (u >= cut.z) { rib.x = cut.z; id.x = q + 0.83; which = 3; } else if (cut.z < rib.y) { rib.y = cut.z; id.y = q + 0.83; } }
  float own = Hash1(q * 7.3 + which * 1.7);
  // how far a rib stands out changes on its way up: it grows out of the wall and goes back into it
  float2 way = Noises(float2(tall / 330 + own * 17, own * 41 + seed));
  float out_ = saturate((0.12 + 0.88 * own) * (0.55 + 0.90 * way.x));
  // each rib is broken at its own heights, aslant, so that no line runs through the whole wall
  float broken = (tall + (f - rib.x) * (Hash1(own * 31) - 0.5) * 0.8 + (rough.y - 0.5) * 26) / (210 + 330 * Hash1(own * 13 + 2)) + own * 9, piece = floor(broken), in_ = frac(broken);
  float below = Hash1(piece * 1.7 + own * 23 - 1.7), here = Hash1(piece * 1.7 + own * 23);
  float step_ = smoothstep(0, (85 + soft) / 330, in_);
  out_ *= lerp(0.58 + 0.48 * below, 0.58 + 0.48 * here, step_);
  // a pillar is round, and each of its pieces is turned another way
  float across = (f - rib.x) / max(rib.y - rib.x, 14) - 0.5;
  out_ += (across * (lerp(below, here, step_) - 0.5) * 0.7 + (in_ - 0.5) * step_ * (Hash1(piece * 3.1 + own * 5) - 0.5) * 0.7) * 0.8;
  out_ = max(out_, 0.05) * lerp(1, 1 - 4 * across * across, 0.62);
  // the cracks: here a hand wide, there closed, and many of them end somewhere
  float2 g = float2(Noises(float2(tall / 260 + id.x * 9.7, id.x * 3.3)).x, Noises(float2(tall / 260 + id.y * 9.7, id.y * 3.3)).x);
  // one in five is a real gap. The others are only where one rib ends and the next one begins
  float2 real = step(0.55, float2(Hash1(id.x * 2.3 + 0.7), Hash1(id.y * 2.3 + 0.7)));
  float2 wide = lerp(2.5, 5 + 16 * g, real), deep = smoothstep(0.42, 0.70, g) * lerp(0.6, 1, real), side_ = float2(f - rib.x, rib.y - f);
  float2 crack = lerp(1, smoothstep(wide * 0.15, wide * 0.55 + 3.5 + soft, side_), deep);
  float shoulder = saturate(min(side_.x, side_.y) / (5 + soft));
  s.pit = min(crack.x, crack.y);
  float form = out_ * lerp(1, shoulder, 0.28) * s.pit;
  // rain has cut furrows into it, and the surface is full of holes
  float faces = 0;
  if (full) faces = ((Facets(w + own * 40) - 0.5) * 0.62 + (InSpace(w / float3(19, 75, 19) + 3) - 0.5) * 0.42) * saturate(1.7 - soft / 22);
  s.high = saturate(form * 0.80 + (faces + 0.14) * (0.35 + 0.65 * s.pit) + (rough.y - 0.5) * 0.16);
  s.own = own;
  s.block = here;
  return s;
}
// soft: in cm, how much wider steps are drawn. A coarse mesh would make teeth of sharp ones
// full: with everything that is small
Stone Beds(float3 w, float3 n, float soft, bool full) {
  float2 rough = float2(InSpace(w / 78), InSpace(w.zyx / 93 + 41));
  // two directions for the way along a wall, and in between a mixture of both
  const float2 a1 = float2(0.80, 0.60), a2 = float2(-0.60, 0.80);
  float2 along = float2(-n.z, n.x) / max(length(n.xz), 0.05);
  float first = smoothstep(0.62, 0.79, abs(dot(along, a1)));
  Stone s = { 0, 0, 0, 0 };
  [unroll] for (int i = 0; i < 2; i++) {
    float part = i < 0.5 ? first : 1 - first;
    [branch] if (part > 0) {
      Stone r = Ribs(dot(w.xz, i < 0.5 ? a1 : a2), w, i < 0.5 ? 1.0 : 5.0, rough, soft, full);
      s.high += r.high * part; s.pit += r.pit * part; s.own += r.own * part; s.block += r.block * part;
    }
  }
  return s;
}
// For the pixel shader, which asks many times: one of the two directions by chance. The mean of some pictures is the mixture
// way: x, y: the direction, z: its number
float3 OneWay(float3 n, float chance) {
  float2 along = float2(-n.z, n.x) / max(length(n.xz), 0.05);
  return smoothstep(0.62, 0.79, abs(dot(along, float2(0.80, 0.60)))) > chance ? float3(0.80, 0.60, 1) : float3(-0.60, 0.80, 5);
}
Stone Look(float3 w, float3 way, float soft, bool full) {
  return Ribs(dot(w.xz, way.xy), w, way.z, float2(InSpace(w / 78), InSpace(w.zyx / 93 + 41)), soft, full);
}
// The same once more, several times as large: terraces and gullies of a mountain
static const float kBig = 4.4;
// The place on the screen, and a distance that is some cm smaller than the true one: for what lies on an old surface
float4 Closer(float3 p, float cm) {
  float A = View.y / (View.y - View.x);
  return float4(p.x / View.z, p.y / View.w, p.z * A - View.x * A * p.z / max(p.z - cm, View.x * 0.5), p.z);
}
// how wide steps are at a distance: the mesh gets coarser, and so does the picture
float Softness(float away) { return clamp(away * 0.0085, 6.5, 60); }
// how far the large shape stands out, in cm. Near things go only as far as nobody bumps into
float FarOut(float away) { return clamp((away - 2200) * 0.014, 0, 360); }
// (the same at every distance, or the rock would shrink when somebody comes closer)
float NearOut(float away) { return 46 * saturate(1.6 - away / 5000); }
float RockOut(float3 w, float3 n, float away) {
  float steep = smoothstep(0.66, 0.34, n.y), near_ = NearOut(away), far_ = FarOut(away), soft = Softness(away);
  float out_ = 1;
  [branch] if (near_ > 0) out_ += Beds(w, n, soft, true).high * near_;
  [branch] if (far_ > 0) out_ += Beds(w / kBig + 57, n, soft / kBig, false).high * far_;
  return out_ * steep * RockSet.y;
}
// how far a place in a triangle is from what is marked at its corners, in cm
float From(float3 mark, float3 a, float3 p1, float3 p2, float3 p3) {
  float many = dot(mark, 1);
  if (many < 0.5) return 1e4;
  if (many > 2.5) return 0;
  // the corner that is not like the two others, and the edge across from it
  float3 odd = many > 1.5 ? 1 - mark : mark;
  float3 q = odd.x > 0.5 ? p2 - p3 : odd.y > 0.5 ? p3 - p1 : p1 - p2;
  return (1 - dot(mark, a)) * length(cross(p2 - p1, p3 - p1)) / max(length(q), 1);
}

// Each corner of the pattern lies somewhere in a triangle of the world
void VS_Rock(float2 k : POSITION, float3 p1 : TEXCOORD0, float2 u1 : TEXCOORD1, float4 n1 : COLOR0, float3 p2 : TEXCOORD2, float2 u2 : TEXCOORD3, float4 n2 : COLOR1, float3 p3 : TEXCOORD4, float2 u3 : TEXCOORD5, float4 n3 : COLOR2, float4 rim : COLOR3, float4 room : COLOR4,
  out float4 o : POSITION, out float2 uv : TEXCOORD0, out float3 p : TEXCOORD1, out float4 w : TEXCOORD2, out float3 n : TEXCOORD3, out float4 light : TEXCOORD4) {
  float3 a = float3(1 - k.x - k.y, k.x, k.y);
  float3 eye = float3(World[0].w, World[1].w, World[2].w);
  float3 old = p1 * a.x + p2 * a.y + p3 * a.z;
  uv = u1 * a.x + u2 * a.y + u3 * a.z;
  float4 all = n1 * a.x + n2 * a.y + n3 * a.z;
  n = normalize(all.xyz * 2 - 1);
  // at a border with something else it goes back to the old surface. At the ground it stays out and goes down into the soil
  // (0.25: a steep slope begins there, and the rock runs out into it)
  float back = smoothstep(0, 60 + 0.5 * FarOut(length(old - eye)), From(step(0.9, rim.xyz), a, p1, p2, p3)) * smoothstep(0, 95, From(step(abs(rim.xyz - 0.25), 0.1), a, p1, p2, p3));
  float foot = 1 - smoothstep(0, 25, From(step(abs(rim.xyz - 0.5), 0.1), a, p1, p2, p3));
  float away = length(old - eye), out_ = RockOut(old, n, away) * back;
  // not into what stands in front of it: water, bridges, houses
  out_ = min(out_, dot(room.xyz, a) * 240 + 1);
  float3 to = old + n * out_ - float3(0, 130 * foot * step(1, out_), 0);
  p = FromWorld(to - eye);
  o = Closer(p, 0.6 + p.z * 0.0006);
  light = float4(lerp(GrassLight[0].rgb, GrassLight[1].rgb, all.a), back);
  w = float4(old, out_);
}
// the light of the sky: much from above, some from the side, little from below
float FromSky(float y) { return y > 0 ? lerp(0.60, 0.92, y) : lerp(0.60, 0.29, -y); }
float4 PS_Rock(float2 uv : TEXCOORD0, float3 p : TEXCOORD1, float4 at : TEXCOORD2, float3 n : TEXCOORD3, float4 light : TEXCOORD4, float2 dot_ : VPOS) : COLOR {
  n = normalize(n);
  // solid: where it is now, with everything that has been done to it
  float3 w = at.xyz;
  float away = length(p), pixel = away * RockSet.x, steep = smoothstep(0.66, 0.34, n.y) * RockSet.y * light.a, soft = max(Softness(away) * 0.6, 2 * pixel);
  float nearOut = NearOut(away), farOut = FarOut(away);
  float small = saturate(1.5 - pixel / 5) * steep, big = saturate(1.5 - pixel / 40) * steep;
  float3 side = normalize(cross(float3(0, 1, 0.001), n)), up = cross(n, side);
  float3 sun = normalize(ToWorld(SunWay.xyz) + float3(0, 0.0001, 0));
  float shines = saturate(Clouds.w) * (1 - 0.8 * Clouds.y);
  // the sun along the wall, for a way of one cm out of it
  float out_ = dot(sun, n);
  float2 slide = float2(dot(sun, side), dot(sun, up)) / max(out_, 0.15);

  float3 oneWay = OneWay(n, Even(dot_ + 19));
  float2 slope = 0;
  float hollow = 1, shade = 1, own = 0.5, block = 0.5, pit = 1;
  // The small shape near the camera, or the large one far away, and in between one of them by chance. Eight looks: three around the place for
  // the slope and the height, two beside it and one above for the sky, two on the way to the sun
  float far__ = saturate(farOut / 60) * big;
  bool large = far__ > Even(dot_ + 53) || small < 0.01, lit = shines > 0.05 && out_ > -0.05;
  float formed_ = large ? max(far__, 0.35 * big) : small;
  [branch] if (formed_ > 0.01) {
    // side, up, softness, 1 / size
    float4 how = large ? float4(max(8, pixel * 1.6) / kBig, farOut * 1.5 / kBig, soft / kBig, 1 / kBig) : float4(max(3, pixel * 1.6), nearOut, soft, 1);
    float3 high = 0;
    // height, pit, sky, sun
    float4 sum = float4(0, 1, 1, 1);
    [unroll] for (int look = 0; look < 8; look++) {
      float2 at_ = look < 0.5 ? float2(how.x, 0) : look < 1.5 ? float2(-0.5, 0.866) * how.x : look < 2.5 ? float2(-0.5, -0.866) * how.x : look < 3.5 ? float2(18, 0) : look < 4.5 ? float2(-18, 0) : look < 5.5 ? float2(0, 45) : slide * (look < 6.5 ? 5 : 18);
      [branch] if (look < 5.5 || lit) {
        Stone s = Look(w * how.w + (large ? 57 : 0) + side * at_.x + up * at_.y, oneWay, how.z, look < 2.5 && !large);
        if (look < 2.5) {
          high = look < 0.5 ? float3(s.high, 0, 0) : look < 1.5 ? float3(high.x, s.high, 0) : float3(high.xy, s.high);
          sum.xy = float2(sum.x + s.high / 3, min(sum.y, s.pit));
          if (look < 0.5) { own = s.own; block = s.block; }
        }
        else if (look < 5.5) sum.z *= 1 - (look < 4.5 ? 0.42 : 0.28) * saturate((s.high - sum.x) * 1.9);
        else sum.w = min(sum.w, 1 - saturate((s.high - sum.x - (look < 6.5 ? 5 : 18) / (large ? 31.0 : nearOut)) * 6));
      }
    }
    slope = float2((2 * high.x - high.y - high.z) / 3, (high.y - high.z) / 1.732) / how.x * how.y * formed_;
    hollow = lerp(1, lerp(large ? 0.78 : 0.62, 1, sum.y) * sum.z * (large ? lerp(0.52, 1.38, sum.x) : lerp(0.58, 1.34, sum.x)), formed_);
    shade = lerp(1, sum.w, formed_);
    own = lerp(0.5, own, large ? 0.5 * formed_ : formed_);
    if (large) block = 0.5; else pit = lerp(1, sum.y, formed_);
  }
  // the shade in corners of the picture comes on top of this
  hollow = max(hollow, 0.46);
  slope *= min(1, 2.4 / max(length(slope), 0.001));
  float3 formed = normalize(n - side * slope.x - up * slope.y);

  float3 solid = ToWorld(p) + float3(World[0].w, World[1].w, World[2].w), wx = ddx(solid), wy = ddy(solid);
  float2 ux = ddx(uv), uy = ddy(uv);
  // The picture gives the color and the grain, and no longer the form: its own light and dark places are taken out. It is laid on from three
  // sides, in two sizes. The noise chooses the side, and the mean of some pictures hides the seam
  float3 share = pow(abs(formed), 5);
  share /= dot(share, 1);
  float chance = Even(dot_);
  float2 q, qx, qy;
  if (chance < share.y) { q = solid.xz; qx = wx.xz; qy = wy.xz; }
  else if (chance < share.y + share.x) { q = float2(solid.z, -solid.y); qx = float2(wx.z, -wx.y); qy = float2(wy.z, -wy.y); }
  else { q = float2(solid.x, -solid.y); qx = float2(wx.x, -wx.y); qy = float2(wy.x, -wy.y); }
  // the picture lies on its side: its layers become furrows that run down
  if (chance >= share.y) { q = q.yx; qx = qx.yx; qy = qy.yx; }
  float which = smoothstep(0.40, 0.60, InSpace(w / 230));
  float size = which > Even(dot_ + 37) ? 1 / 760.0 : 1 / 330.0;
  float3 mean = tex2Dlod(Picture, float4(uv, 0, 12)).rgb;
  // a picture that is green or yellow as a whole: soil and grass on the rock
  float soil = max(saturate((mean.g - max(mean.r * 0.86, mean.b * 1.35)) * 16), saturate((mean.g / max(mean.b, 0.01) - 1.55) * 2.5) * saturate((mean.g / max(mean.r, 0.01) - 0.78) * 12));
  float3 c1 = tex2Dgrad(Picture, q * size, qx * size, qy * size).rgb, soft1 = tex2Dlod(Picture, float4(q * size, 0, 3.4)).rgb;
  float3 grain = (c1 + 0.05) / (soft1 + 0.05);
  float nearer = saturate(1.6 - away / 420);
  [branch] if (nearer > 0) {
    float3 c3 = tex2Dgrad(Picture, q / 104 + 0.3, qx / 104, qy / 104).rgb, soft3 = tex2Dlod(Picture, float4(q / 104 + 0.3, 0, 3.4)).rgb;
    grain = lerp(grain, lerp(1, grain, 0.45) * (c3 + 0.05) / (soft3 + 0.05), nearer);
  }
  // how many pixels of the picture one of the screen covers: magnified spots are no grain
  float drawn = saturate(max(length(qx), length(qy)) * size * 512 * 1.3);
  float3 paint = lerp(mean, soft1, 0.35) * pow(max(grain, 0.05), lerp(0.28, 0.80, max(drawn, nearer)));
  // grass that is painted on the rock stays what it is
  float3 painted = tex2Dgrad(Picture, uv, ux, uy).rgb, around = tex2Dlod(Picture, float4(uv, 0, 4)).rgb;
  float green = saturate((around.g - max(around.r * 0.97, around.b * 1.15)) * 14);
  // on what looks up it gets the color of the grass around it, and a steep wall is bare
  float grows = green * smoothstep(0.10, 0.35, n.y) * smoothstep(0.42, 0.60, formed.y + (InSpace(w / 34 + 3) - 0.5) * 0.45 + (InSpace(w / 110 + 13) - 0.5) * 0.35);
  painted = lerp(dot(painted, kLight) * float3(0.66, 1.0, 0.52), painted, 0.18) * 0.90;
  paint = lerp(paint, painted, grows);
  paint = lerp(paint, dot(paint, kLight) * float3(1.12, 1.0, 0.84), (green - grows) * 0.8);
  green = grows;
  float top = soil * smoothstep(0.10, 0.35, n.y) * smoothstep(0.44, 0.62, formed.y + (InSpace(w / 34 + 6) - 0.5) * 0.45 + (InSpace(w / 110 + 13) - 0.5) * 0.35);
  paint = lerp(paint, dot(paint, kLight) * float3(0.66, 1.02, 0.50), top * 0.88);
  paint = lerp(paint, dot(paint, kLight) * float3(1.08, 0.99, 0.86), soil * (1 - top));
  // the light of the game is yellow enough
  paint *= float3(0.93, 1.0, 1.10);
  // from close by: stone has a grain of its own
  float close = saturate(1.4 - away / 750);
  float2 fine = 0;
  // the last two cm come from the picture itself: what is bright in it stands out a little
  float carved = saturate(1.6 - away / 1300) * (1 - green);
  [branch] if (carved > 0) {
    float4 h = lerp(tex2Dgrad(Soft, q * size, qx * size, qy * size), tex2Dgrad(Soft, q / 104 + 0.3, qx / 104, qy / 104), nearer * 0.7);
    fine += (h.gb - 0.5) * 2.6 * carved;
    paint *= lerp(1, lerp(0.74, 1.18, h.r), carved);
  }
  [branch] if (close > 0) {
    float4 g = tex2Dgrad(DetailMap, q / 64, qx / 64, qy / 64), g2 = tex2Dgrad(DetailMap, q / 17.3 + 0.37, qx / 17.3, qy / 17.3);
    fine += ((g.rg - 0.5) * 0.50 + (g2.rg - 0.5) * 0.45 * saturate(1.5 - away / 250)) * close;
    paint *= 1 + ((g.a - 0.5) * 0.75 + (g2.a - 0.5) * 0.5 * saturate(1.5 - away / 250)) * close;
  }
  // holes and edges of a hand and of a finger
  float rough_ = saturate(1.5 - pixel / 2.2) * steep;
  [branch] if (rough_ > 0.01) {
    float3 v = w / float3(15, 24, 15), v2 = w / 6.3 + 11;
    float2 e_ = float2(0.13, 0);
    float h0 = InSpace(v), h1 = InSpace(v2);
    fine += float2(InSpace(v + side * e_.x) - h0, InSpace(v + up * e_.x) - h0) * 3.0 * rough_;
    fine += float2(InSpace(v2 + side * e_.x) - h1, InSpace(v2 + up * e_.x) - h1) * 1.5 * rough_ * saturate(1.5 - pixel / 0.8);
    float hole = smoothstep(0.34, 0.16, h0) * 0.55 + smoothstep(0.32, 0.12, h1) * 0.30;
    paint *= 1 - hole * rough_;
    hollow *= 1 - 0.35 * hole * rough_;
  }
  float3 bent = normalize(formed - side * fine.x - up * fine.y);

  // ribs have their own tones, water has run down, lichen and moss
  float bare = steep * (1 - green);
  float3 tone = lerp(float3(1.07, 1.0, 0.89), float3(0.96, 1.0, 1.03), frac(own * 5.3)) * lerp(0.72, 1.20, own) * lerp(0.86, 1.12, block);
  paint *= lerp(1, tone, bare);
  paint = lerp(paint, (dot(paint, kLight) * 0.80 + 0.075) * float3(1.05, 1.0, 0.90), 0.72 * bare);
  float streak = smoothstep(0.62, 0.84, InSpace(float3(w.x, w.y * 0.09, w.z) / 31)) * smoothstep(0.35, 0.65, InSpace(w / 150 + 9)) * saturate(1 - formed.y * 3);
  paint *= 1 - 0.36 * streak * bare;
  float grey = dot(paint, kLight), spots = InSpace(w / 15 + 2) * 0.55 + InSpace(w / 52) * 0.45;
  paint = lerp(paint, max(grey, 0.14) * float3(1.26, 1.24, 1.10), 0.30 * smoothstep(0.60, 0.72, spots) * saturate(formed.y * 2 + 0.3) * bare);
  float moss = smoothstep(0.10, 0.35, n.y) * smoothstep(0.45, 0.85, formed.y) * smoothstep(0.52, 0.66, InSpace(w / 74 + 8)) * bare;
  paint = lerp(paint, float3(0.17, 0.185, 0.075) * lerp(0.7, 1.4, grain.g * 0.6), 0.65 * moss);
  if (RockSet.w > 0) paint = 0.35;

  // The world was lit for a flat wall. How much more or less this place gets than the wall
  float sky = FromSky(bent.y) / FromSky(clamp(n.y, -0.3, 0.3)) * hollow;
  float flat_ = saturate(out_), here = saturate(dot(bent, sun)) * shade;
  float3 much = sky * lerp(float3(1.03, 1.0, 0.90), float3(0.97, 1.0, 1.06), bent.y * 0.5 + 0.5) + shines * 1.15 * (here - flat_ * 0.60) * float3(1.06, 1.0, 0.90);
  // where the sun does not get to, the light of the game is very low
  float lift = lerp(1.95, 1.32, saturate(dot(light.rgb, kLight) * 2.2));
  float3 c = paint * (light.rgb + 0.035) * max(much, float3(0.36, 0.33, 0.29)) * lift;
  // grass is green, whatever color the light has
  float turf = max(grows, top * 0.9);
  c = lerp(c, dot(c, kLight) * float3(1.04, 1.0, 0.42), 0.75 * turf);
  c = lerp(saturate(c), Above.rgb, FogKept(away, Sea.y, Sea.z));
  return float4(c, 1);
}

// Waterfalls. The game has a picture for them that nobody sees in the haze. Streaks that run down, white where the water starts and where it lands
void VS_Fall(float3 at : POSITION, float3 where_ : TEXCOORD0, out float4 o : POSITION, out float4 t : TEXCOORD0, out float3 p : TEXCOORD1) {
  p = FromWorld(at - float3(World[0].w, World[1].w, World[2].w));
  o = Closer(p, 12 + p.z * 0.002);
  // x: across, y: height, z: how far below the edge, w: how far above the foot
  t = float4(where_.z, at.y, where_.xy);
}
float4 PS_Fall(float4 t : TEXCOORD0, float3 p : TEXCOORD1) : COLOR {
  float time = Above.w, away = length(p), pixel = away * RockSet.x;
  // it gets faster on its way down, and tears into threads
  float down = t.y + 620 * time, torn = saturate(t.z / 500);
  float wide = Noises(float2(t.x / 42, down / 640)).x, thin = Noises(float2(t.x / 13 + wide * 2, down / 260)).x, drops = Noises(float2(t.x / 5.5, down / 90)).x;
  float streak = wide * 0.45 + lerp(thin, 0.5, saturate(pixel / 14 - 0.3)) * 0.35 + lerp(drops, 0.5, saturate(pixel / 5 - 0.3)) * 0.20;
  float foam = saturate(exp(-t.w / 130) * 1.1 + exp(-t.z / 45) * 0.5);
  float light = dot(GrassLight[1].rgb, kLight) + 0.05;
  float3 c = lerp(float3(0.25, 0.33, 0.37), float3(0.74, 0.80, 0.82), saturate((streak - 0.34) * 1.7 + foam * 0.7)) * light * 0.80 * lerp(1, Above.rgb / max(dot(Above.rgb, kLight), 0.02), 0.12);
  float a = saturate(0.90 + (streak - 0.40) * 0.9 * torn + foam * 0.4);
  c = lerp(saturate(c), Above.rgb, FogKept(away, Sea.y, Sea.z));
  return float4(c, a);
}

// how high in cm, 1 = stones that are bodies, pixels of the height map
float4 WallSet : register(c76);
// Stones of a rough wall. They do not come from the picture, which is cut off at every corner of a house, but are bodies in space: what looks
// out of one side of a corner looks out of the other side as well. Each stone is what lies closer to its middle than to any other one
// xyz: the way to the neighbour, w: cm to the gap between them. own: a number for each stone
float4 Bodies(float3 w, out float own) {
  // rows, a little crooked
  float3 size = float3(45, 19, 45), q = w / size;
  q.y += (Noises(w.xz / 210).x - 0.5) * 0.7;
  float3 cell = floor(q - 0.5), first = 0, second = 0;
  float near_ = 1e6, next = 1e6, one = 0;
  [unroll] for (int i = 0; i < 8; i++) {
    float3 c = cell + float3(i % 2, (i / 2) % 2, i / 4), m = fmod(abs(c), 97);
    float number = dot(m, float3(1.0, 17.13, 5.71));
    // every second row is shifted by half a stone
    float3 middle = (c + 0.5 + (float3(Hash1(number), Hash1(number + 3.1), Hash1(number + 7.7)) - 0.5) * float3(0.62, 0.42, 0.62) + float3(0.5, 0, 0.5) * (frac(c.y * 0.5) - 0.25) * 0.9 - q) * size;
    // flat stones: up and down counts more
    float d = length(middle * float3(1, 1.55, 1));
    if (d < near_) { next = near_; second = first; near_ = d; first = middle; one = number; }
    else if (d < next) { next = d; second = middle; }
  }
  own = Hash1(one + 1.3);
  float3 way = second - first;
  float l = max(length(way), 1);
  // the plane in the middle between both
  return float4(way / l, max(dot((first + second) * 0.5, way / l), 0));
}
// 0 in the gap, 1 on the face. No stone stands out as far as the next one
float BodyHigh(float gap, float own, float soft) { return smoothstep(0.3, 5.0 + soft, gap) * (0.62 + 0.38 * own); }
#ifdef VERTEX
// Walls, roofs and beams: the height map of their picture moves the corners
sampler WallHeights : register(s1);
void VS_Wall(float2 k : POSITION, float3 p1 : TEXCOORD0, float2 u1 : TEXCOORD1, float4 n1 : COLOR0, float3 p2 : TEXCOORD2, float2 u2 : TEXCOORD3, float4 n2 : COLOR1, float3 p3 : TEXCOORD4, float2 u3 : TEXCOORD5, float4 n3 : COLOR2, float4 rim : COLOR3, float4 room : COLOR4,
  out float4 o : POSITION, out float4 light : COLOR0, out float2 uv : TEXCOORD0, out float3 p : TEXCOORD1, out float3 n : TEXCOORD2, out float inside : TEXCOORD3) {
  float3 a = float3(1 - k.x - k.y, k.x, k.y);
  float3 eye = float3(World[0].w, World[1].w, World[2].w);
  float3 old = p1 * a.x + p2 * a.y + p3 * a.z;
  uv = u1 * a.x + u2 * a.y + u3 * a.z;
  float4 all = n1 * a.x + n2 * a.y + n3 * a.z;
  float3 way = normalize(all.xyz * 2 - 1), flat_ = normalize(cross(p2 - p1, p3 - p1) + 1e-6);
  if (dot(flat_, way) < 0) flat_ = -flat_;
  float back = smoothstep(0, 9, From(step(0.9, rim.xyz), a, p1, p2, p3)), away = length(old - eye);
  // Corners of a house (0.75): the last hand of the wall turns towards the other side, and the edge is worn off
  float turn = 1 - smoothstep(0, 15, From(step(abs(rim.xyz - 0.75), 0.06), a, p1, p2, p3));
  way = normalize(lerp(flat_, way, max(turn, 0.02)));
  // how much of the picture lies between two corners
  float2 e1 = u2 - u1, e2 = u3 - u1;
  float dense = sqrt(abs(e1.x * e2.y - e1.y * e2.x) / max(length(cross(p2 - p1, p3 - p1)), 1));
  float lod = log2(max(dense * Softness(away) * 0.55 * WallSet.z, 1));
  float high = 0;
  [branch] if (WallSet.y > 0.5) { float own; float4 b = Bodies(old, own); high = BodyHigh(b.w, own, Softness(away) * 0.5); }
  else high = tex2Dlod(WallHeights, float4(uv, 0, lod)).r;
  // (never behind the old wall, or it would be seen)
  float out_ = 0.6 + (high * WallSet.x + 5 * (1 - turn * turn)) * back * saturate(2 - away / 1900) * min(RockSet.y, 1.5);
  p = FromWorld(old + way * out_ - eye);
  o = Closer(p, 0.4 + p.z * 0.0006);
  // the picture is laid on as on the flat wall
  p = FromWorld(old - eye);
  n = way;
  inside = back;
  light = float4(lerp(GrassLight[0].rgb, GrassLight[1].rgb, all.a), 1);
}
#endif

// A wall of stones: each of them has a round face, its own tone and a shadow on its neighbours, and the mortar lies in the dark
float4 PS_Wall(float4 light : COLOR0, float2 uv : TEXCOORD0, float3 p : TEXCOORD1, float3 n : TEXCOORD2, float inside : TEXCOORD3) : COLOR {
  n = normalize(n);
  float2 ux = ddx(uv), uy = ddy(uv);
  float3 wx = ToWorld(ddx(p)), wy = ToWorld(ddy(p));
  float away = length(p), pixel = away * RockSet.x;
  // how the picture runs over the wall: pictures for each cm, as two directions in the world
  float3 a = cross(wy, n), b = cross(n, wx);
  float det = dot(wx, a);
  det = abs(det) < 1e-9 ? 1e-9 : det;
  float3 gu = (a * ux.x + b * uy.x) / det, gv = (a * ux.y + b * uy.y) / det;
  // the heights of whole stones, without the grain of their surface
  float texels = max(length(ux), length(uy)) * WallSet.z, lod = max(log2(max(texels, 0.001)), 1.6), step_ = exp2(lod) / WallSet.z;
  float h = tex2Dlod(Soft, float4(uv, 0, lod)).r;
  float dx = tex2Dlod(Soft, float4(uv + float2(step_, 0), 0, lod)).r - tex2Dlod(Soft, float4(uv - float2(step_, 0), 0, lod)).r;
  float dy = tex2Dlod(Soft, float4(uv + float2(0, step_), 0, lod)).r - tex2Dlod(Soft, float4(uv - float2(0, step_), 0, lod)).r;
  float around = tex2Dlod(Soft, float4(uv, 0, lod + 2.6)).r, wide = tex2Dlod(Soft, float4(uv, 0, 12)).r;
  float there = saturate(1.7 - pixel / 4);
  float3 slope = (gu * dx + gv * dy) / (2 * step_) * WallSet.x * 1.15 * there;
  slope *= min(1, 1.9 / max(length(slope), 0.001));
  // and the grain, only for the light
  float4 fine = tex2Dgrad(Soft, uv, ux, uy);
  slope += (gu * (fine.g - 0.5) + gv * (fine.b - 0.5)) * 190 * saturate(1.5 - away / 1500);
  float3 bent = normalize(n - slope), sun = normalize(ToWorld(SunWay.xyz) + float3(0, 0.0001, 0));
  float shines = saturate(Clouds.w) * (1 - 0.8 * Clouds.y), out_ = dot(sun, n);
  // a stone throws its shadow
  float shade = 1;
  [branch] if (shines > 0.05 && out_ > 0 && there > 0) {
    float3 along = (sun - n * out_) / max(out_, 0.25);
    float2 slide = float2(dot(gu, along), dot(gv, along));
    [unroll] for (int i = 1; i <= 4; i++) { float far_ = i * i * 0.85; shade = min(shade, 1 - saturate((tex2Dlod(Soft, float4(uv + slide * far_, 0, lod)).r - h - far_ / WallSet.x) * 5)); }
    shade = lerp(1, shade, there);
  }
  // deep places get little of the sky
  float low = saturate((around - h) * 3.2 + (wide - h) * 1.1), hollow = lerp(1, lerp(1.10, 0.36, low), there);
  float3 c = tex2Dgrad(Picture, uv, ux, uy).rgb, soft = tex2Dlod(Picture, float4(uv, 0, max(lod + 2.2, 4))).rgb, mean = tex2Dlod(Picture, float4(uv, 0, 12)).rgb;
  // stones as bodies: the picture only gives them their colors and the grain of their surface
  [branch] if (WallSet.y > 0.5) {
    float3 place = ToWorld(p) + float3(World[0].w, World[1].w, World[2].w);
    float own, smooth_ = clamp(pixel * 1.4, 0, 14);
    float4 body = Bodies(place, own);
    float face = BodyHigh(body.w, own, smooth_), rough = InSpace(place / 9), rougher = InSpace(place.zxy / 4.1 + 7);
    // round shoulders towards the gap, a face that is turned a little in its own way, and dents
    float3 toGap = body.xyz - n * dot(body.xyz, n), own3 = float3(Hash1(own * 91), Hash1(own * 57 + 2), Hash1(own * 33 + 5)) - 0.5;
    float edge = 1 - smoothstep(0.5, 6.5 + smooth_, body.w), close = saturate(1.5 - away / 900);
    bent = n + (toGap * edge * 0.85 + (own3 - n * dot(own3, n)) * 0.55) * there;
    float3 dent = float3(InSpace(place / 9 + float3(0.12, 0, 0)) - rough, InSpace(place / 9 + float3(0, 0.12, 0)) - rough, InSpace(place / 9 + float3(0, 0, 0.12)) - rough) * 1.9 * close;
    bent = normalize(bent - (dent - n * dot(dent, n)) - (gu * (fine.g - 0.5) + gv * (fine.b - 0.5)) * 110 * close);
    // the stone above and beside it takes the light away
    hollow = lerp(1, lerp(0.46, 1.16, smoothstep(0.0, 4.5 + smooth_, body.w)) * (0.86 + 0.22 * own), there);
    shade = 1;
    [branch] if (shines > 0.05 && out_ > 0 && there > 0) {
      float3 along = (sun - n * out_) / max(out_, 0.25);
      float other;
      float4 up_ = Bodies(place + along * 4.5, other);
      shade = 1 - saturate((BodyHigh(up_.w, other, smooth_) - face - 4.5 / WallSet.x) * 5) * there;
    }
    // each stone has the color of some place in the picture
    float3 stone = tex2Dlod(Picture, float4(frac(own * float2(7.13, 13.7)), 0, 3.6)).rgb, grit = (c + 0.05) / (tex2Dlod(Picture, float4(uv, 0, max(lod + 0.6, 2.2))).rgb + 0.05);
    float3 body_ = lerp(mean, stone, 0.75) * lerp(0.92, 1.42, own) * pow(max(grit, 0.05), 0.8) * (0.80 + 0.40 * rough) * (0.88 + 0.24 * rougher);
    float3 mortar = dot(mean, kLight) * float3(0.92, 0.86, 0.74) * (0.7 + 0.6 * rougher);
    c = lerp(mortar, body_, lerp(1, smoothstep(0.4, 2.2 + smooth_, body.w), there));
    soft = mean = c;
  }
  // the shadows that are painted into the picture make room for the real ones
  c = lerp(c, c * (dot(mean, kLight) + 0.04) / (dot(soft, kLight) + 0.04), 0.35);
  float grey = dot(c, kLight);
  c = lerp(c, c * (dot(mean, kLight) * 0.6 + 0.4 * grey + 0.02) / (grey + 0.02), 0.30 * there);
  // no stone has the color of the next one. The ground makes walls dirty, and the rain washes them
  float tone = tex2Dlod(Picture, float4(uv * 0.5 + 0.21, 0, max(lod + 1.2, 3))).g / max(mean.g, 0.02);
  float3 w = ToWorld(p) + float3(World[0].w, World[1].w, World[2].w);
  c *= lerp(1, clamp(tone, 0.72, 1.32), 0.55) * lerp(0.86, 1.12, InSpace(w / 170));
  c *= lerp(1, float3(0.90, 0.95, 0.80), 0.35 * smoothstep(0.55, 0.75, InSpace(float3(w.x, w.y * 0.35, w.z) / 95 + 4)));
  [branch] if (away < 900 && Detail.x > 0) {
    float2 q = uv * 5;
    float4 g = tex2Dgrad(DetailMap, q, ux * 5, uy * 5);
    c *= 1 + (g.a - 0.5) * 0.9 * saturate(1.4 - away / 650) * Detail.x;
  }
  // the upper edge of a stone against its lower one: in the shade this is all the light that shows its shape
  float sky = FromSky(bent.y) / FromSky(clamp(n.y, -0.3, 0.8)) * hollow * (1 + 0.55 * clamp(bent.y - n.y, -0.8, 0.8));
  float3 much = sky + shines * 1.25 * (saturate(dot(bent, sun)) * shade - saturate(out_) * 0.62) * float3(1.06, 1.0, 0.90);
  c *= (Golden(light.rgb) + 0.02) * max(much, 0.20) * lerp(1.90, 1.20, saturate(dot(light.rgb, kLight) * 2.2));
  c = lerp(saturate(c), Above.rgb, FogKept(away, Sea.y, Sea.z));
  return float4(c, 1);
}

// Where things touch the ground a shadow map is too coarse. A short look over the picture towards the sun finds what stands there
float Touching(float3 p, float3 n, float2 pixel) {
  float3 from = p + n * (0.8 + p.z * 0.002);
  float turn = Even(pixel), dark = 0, reach = 42, thick = 14 + p.z * 0.01;
  for (int j = 0; j < 11; j++) {
    float s = (j + turn) / 11;
    float3 q = from + SunWay.xyz * reach * s * s;
    float behind = q.z - Far(Raw(OnScreen(q)));
    dark = max(dark, step(0.6 + q.z * 0.0025, behind) * step(behind, thick) * (1 - s * s));
  }
  return 1 - dark * saturate(2 - p.z / 1200);
}
// 1 = in the sun
float Lit(float3 w, float3 n, float2 pixel) {
  float turn = Even(pixel) * 6.2831853;
  float lean = 1 - saturate(dot(n, normalize(ToWorld(SunWay.xyz))));
  float4 a = float4(w + n * (2.0 + 2.5 * lean), 1);
  float3 m = float3(dot(ShadowNear[0], a), dot(ShadowNear[1], a), dot(ShadowNear[2], a));
  float rim = max(abs(m.x), abs(m.y)), use = 1 - smoothstep(0.82, 0.97, rim), near = 0, wide = 0;
  [branch] if (use > 0) {
    float2 t = float2(m.x * 0.5 + 0.5, 0.5 - m.y * 0.5) + 0.5 / 2048;
    // how far away is what throws the shadow? The farther, the softer
    float gap = 0, count = 0.001;
    for (int k = 0; k < 6; k++) {
      float s, c;
      sincos(turn + k * 2.3999632, s, c);
      float d = m.z - tex2Dlod(NearMap, float4(t + float2(c, s) * sqrt((k + 0.5) / 6) * 0.003, 0, 0)).r;
      gap += max(d, 0);
      count += step(0.0002, d);
    }
    float soft = clamp(gap / count * 0.10, 0.00055, 0.0024);
    for (int i = 0; i < 20; i++) {
      float s, c;
      sincos(turn + i * 2.3999632, s, c);
      float2 q = t + float2(c, s) * sqrt((i + 0.5) / 20) * soft;
      near += step(m.z - 0.00016, tex2Dlod(NearMap, float4(q, 0, 0)).r) * step(m.z - 0.00022, tex2Dlod(PeopleMap, float4(q, 0, 0)).r);
    }
    near /= 20;
  }
  [branch] if (use < 1) {
    float4 b = float4(w + n * 9, 1);
    float3 f = float3(dot(ShadowFar[0], b), dot(ShadowFar[1], b), dot(ShadowFar[2], b));
    float2 t = float2(f.x * 0.5 + 0.5, 0.5 - f.y * 0.5) + 0.5 / 2048;
    for (int i = 0; i < 9; i++) {
      float s, c;
      sincos(turn + i * 2.3999632, s, c);
      wide += step(f.z - 0.0007, tex2Dlod(FarMap, float4(t + float2(c, s) * sqrt((i + 0.5) / 9) * 0.0009, 0, 0)).r);
    }
    wide = lerp(wide / 9, 1, smoothstep(0.85, 0.98, max(abs(f.x), abs(f.y))));
  }
  return lerp(wide, near, use);
}

// a net of thin lines, like foam, with small bubbles
float Lace(float2 w, float time) {
  float grain = (Noises(w / 3.4 + time * 0.2).x - 0.5) * 0.26 + (Noises(w / 1.5 + 4.4).x - 0.5) * 0.18;
  w += (float2(Noises(w / 47 + time * 0.10).x, Noises(w / 43 + 9.1 - time * 0.08).x) - 0.5) * 34;
  float a = 1 - abs(Noises(w / 23).x * 2 - 1), b = 1 - abs(Noises(w / 9.7 + 3.3).x * 2 - 1), c = Noises(w / 71 + 5.5).x;
  return saturate(a * a * 0.58 + b * b * 0.42 + (c - 0.5) * 0.5 + grain);
}

// how high the sea runs up its shore just now, in cm
float Front(float2 w) {
  float tide = 0.5 + 0.5 * sin(Above.w * 0.70 + Noises(w / 460).x * 9), torn = Noises(w / 58 + Above.w * 0.03).x * 0.6 + Noises(w / 17).x * 0.3 + Noises(w / 6).x * 0.1;
  return (1.5 + 13 * tide) * (0.25 + 1.3 * torn);
}

// before water, smoke and glass are drawn: they are not in the depth map, and what is behind them must not shine through
float4 PS_Early(float2 t : TEXCOORD0) : COLOR {
  float3 c = tex2D(Picture, t).rgb;
  float d0 = Raw(t);
  bool sky = Sky(d0);
  // without the clouds of the game the sky is even already
  [branch] if (sky && Clouds.x <= 0) {
    float3 even = SoftSky(t, c), star = max(c - even, 0);
    c = lerp(c, even, saturate(0.85 * More.z));
    // smoothing takes the stars away. At night they come back, brighter than before
    c += star * 2.2 * saturate(More.z) * (Night());
  }
  [branch] if (sky && Clouds.x > 0) {
    float night = Night();
    [branch] if (night > 0) {
      float3 way = normalize(ToWorld(Place(t, 1)));
      float high = saturate(way.y);
      // darker above
      c *= lerp(1, lerp(1.15, 0.55, sqrt(high)), night * Clouds.x);
      c += Stars(way) * night * Clouds.x * smoothstep(0.02, 0.25, high) * (1 - Clouds.y);
    }
    [branch] if (night < 1) {
      // the sun, the moon and the barrier are brighter than the sky of the game, and stay
      float3 way = normalize(ToWorld(Place(t, 1))), more = max(c - Above.rgb * 1.12 - 0.02, 0);
      c = lerp(SkyIn(way, normalize(ToWorld(SunWay.xyz) + float3(0, 0.0001, 0))) + more, c, night);
    }
    // a cloud is no thing: it is as bright as the light that comes through it
    float2 e = Pixel.xy * 0.75;
    float4 cloud = (tex2Dlod(Soft, float4(t + e, 0, 0)) + tex2Dlod(Soft, float4(t - e, 0, 0)) + tex2Dlod(Soft, float4(t + float2(e.x, -e.y), 0, 0)) + tex2Dlod(Soft, float4(t + float2(-e.x, e.y), 0, 0))) / 4;
    // Gothic I: the lightning of the barrier is brighter than its sky, and in front of the clouds
    float3 bolt = Shore.z > 0 ? max(c - Above.rgb * 1.20 - 0.03, 0) * Shore.z : 0;
    c = c * (1 - cloud.a) + cloud.rgb;
    c = 1 - (1 - saturate(c)) * (1 - saturate(bolt * (0.5 + 0.9 * cloud.a)));
  }
  [branch] if (!sky) {
    // shade, but not on what shines by itself
    float4 corner = tex2D(Corner, t);
    float bright = max(c.r, max(c.g, c.b)), shade = lerp(1, corner.a, saturate(More.w * (1 - 0.7 * smoothstep(0.6, 0.95, bright))));
    float z = Far(d0), clear = Clear(z);
    float3 p = Place(t, z), n = Surface(t, Pixel.xy, z, p), wn, w = ToWorld(p) + float3(World[0].w, World[1].w, World[2].w);
    // Everything here is made of flat pieces. The mean of the surfaces around a place, 2.5 cm away, makes faces, barrels and trunks round
    float3 soft = n;
    [branch] if (z < 1500) {
      float2 way = max(float2(2.5 / (z * View.z * 2), 2.5 / (z * View.w * 2)), Pixel.xy * 1.5);
      for (int k = 0; k < 4; k++) {
        float2 q = t + float2(k == 0 ? 1 : k == 1 ? -1 : 0, k == 2 ? 1 : k == 3 ? -1 : 0) * way;
        float zq = Far(Raw(q));
        if (abs(zq - z) < 6 + z * 0.01) soft += Surface(q, Pixel.xy, zq, Place(q, zq));
      }
      soft = normalize(lerp(n, soft, saturate(2 - z / 750)));
    }
    wn = ToWorld(soft);
    // the color of the thing itself is not known. A brightened picture is near enough
    float3 self = c / max(bright, 0.12) * lerp(0.35, 0.75, saturate(bright * 1.6));
    c *= shade;
    float cloudy = 0, inSun = 0.5;
    [branch] if (Rain.y > 0 && clear > 0) cloudy = CloudShade(w) * Rain.y;
    c *= lerp(1, float3(0.80, 0.83, 0.88), cloudy * clear);
    [branch] if (ShadowSet.x > 0 && clear > 0) {
      // what is dark already has its shadow painted on
      float free = saturate(0.10 + dot(c, kLight) * 2.6);
      float3 sunWay = normalize(ToWorld(SunWay.xyz));
      float facing = dot(wn, sunWay);
      // grass and leaves are cards that stand in all directions. A meadow as a whole looks up. Where the picture is that rough, so does each blade
      float2 wide = Pixel.xy * 3;
      float rough = abs(Far(Raw(t + float2(wide.x, 0))) + Far(Raw(t - float2(wide.x, 0))) - 2 * z) + abs(Far(Raw(t + float2(0, wide.y))) + Far(Raw(t - float2(0, wide.y))) - 2 * z);
      facing = lerp(facing, max(facing, 0.35 + 0.45 * sunWay.y), saturate((rough / (z * 0.02 + 3) - 0.5) * 1.5) * saturate(2 - z / 9000));
      // what is turned away from the sun needs no look at the map
      float sun = 0.4;
      [branch] if (facing > -0.10) { sun = Lit(w, wn, t / Pixel.xy); [branch] if (sun > 0.05 && z < 2400) sun *= Touching(p, n, t / Pixel.xy); }
      // what is turned away from the sun gets none anyway
      sun = min(sun, smoothstep(-0.10, 0.25, facing) * 0.6 + 0.4);
      // Two lights: the sky, cool and from everywhere, and the sun. How warm they are changes with the hour
      float3 skyLight = lerp(float3(0.80, 0.94, 1.26), 1, 0.25) * 0.43, sunLight = lerp(1, SunColor.rgb / max(dot(SunColor.rgb, kLight), 0.05), 0.70) * 1.24;
      float direct = saturate((sun - 0.4) / 0.6) * saturate(facing * 0.75 + 0.30);
      inSun = direct;
      float3 both = skyLight * lerp(1, 1.30, 1 - free) + sunLight * direct * (1 - 0.7 * cloudy);
      c = Screen(Linear(c) * lerp(1, both, saturate(ShadowSet.x) * (1 - 0.35 * cloudy) * clear));
    }
    // Everything green has the same yellow in it. In the shade leaves look bluer, because only the sky lights them
    float green = saturate((c.g / max(c.r, 0.01) - 0.92) * 6) * saturate((c.g / max(c.b, 0.01) - 1.15) * 3) * (1 - Night()) * clear;
    c.b += 0.16 * c.g * green * (1 - inSun * 0.7);
    c.r *= lerp(1, lerp(0.88, 0.97, inSun), green);
    c = lerp(c, dot(c, kLight), 0.12 * green);
    // lightning
    c *= 1 + Rain.x * Rain.w * 1.6 * clear;
    c += self * corner.rgb * Light.y * lerp(1, shade, 0.5);

    // land that the water has just left is dark and shines a little
    [branch] if (z < 4500) {
      float2 over = w.yy - Shore.xy, reach = float2(26 + 16 * sin(Above.w * 0.35 + w.x / 330 + w.z / 410), 7) * (0.6 + 0.8 * Noises(w.xz / 90).x);
      float2 damp = saturate(1 - over / reach) * step(-9, over);
      float wetland = smoothstep(0, 0.45, max(damp.x, damp.y)) * (1 - z / 4500);
      // a thin sheet of the sea runs up the sand and back again, with foam at its front
      float front = Front(w.xz), sheet = smoothstep(front, front * 0.86, over.x) * step(-9, over.x) * step(0.35, wn.y) * (1 - z / 4500);
      c *= 1 - float3(0.46, 0.42, 0.38) * wetland;
      [branch] if (sheet > 0) {
        float dark = Night(), net = Lace(w.xz, Above.w);
        float3 air = lerp(dot(Above.rgb, float3(0.4, 0.4, 0.2)), Above.rgb, 0.35) + float3(0.050, 0.064, 0.098) * dark;
        c = lerp(c, c * float3(0.78, 0.90, 0.92) + air * 0.07, sheet);
        float edge = smoothstep(0.62, 0.97, over.x / front) * (0.45 + 0.55 * smoothstep(0.15, 0.5, net)), rest = smoothstep(0.52, 0.80, net) * 0.75;
        c = lerp(c, min(air * lerp(1.15, 1.60, net) + float3(0.13, 0.145, 0.18) * dark, 0.95), sheet * max(edge, rest) * 0.88 * clear);
      }
      c += lerp(dot(Above.rgb, kLight), Above.rgb, 0.4) * wetland * (0.03 + 0.30 * pow(1 - saturate(dot(-normalize(p), n)), 3)) * clear;
    }

    // rain: what looks up gets dark and shines, most of all in puddles
    [branch] if (Weather.y > 0) {
      // (farther away the edges of the polygons would show in a puddle)
      float flat_ = smoothstep(0.88, 0.99, wn.y), pool = smoothstep(0.50, 0.68, Noise(w.xz / 170) * 0.7 + Noise(w.xz / 47) * 0.3) * (1 - smoothstep(1200, 2500, z));
      float wet = Weather.y * flat_ * saturate(1.3 - z / 4500) * clear;
      c *= 1 - 0.30 * wet;
      if (Rain.z > 0 && z < 900) { float2 g = Rings(w.xz) * 0.10 * pool; n = normalize(n + FromWorld(float3(g.x, 0, g.y))); }
      float3 way = reflect(normalize(p), n);
      float grazing = pow(1 - saturate(dot(-normalize(p), n)), 3);
      [branch] if (wet > 0.05) {
        float4 seen = Mirror(p + n * 2, way, 4 + 8 * Even(t / Pixel.xy));
        // what is not in the picture is the grey sky
        float3 grey = lerp(Haze(ToWorld(way)), dot(Above.rgb, kLight), 0.6 * Clouds.y) * 0.75, shine = lerp(grey, seen.rgb, saturate(seen.a));
        c = lerp(c, shine, wet * lerp(0.05, 0.40, pool) * lerp(0.35, 1, grazing));
      }
    }

    // torches and fires, for each pixel
    // caves and houses: dark things gain most, lights stay
    [branch] if (Inside.x > 0) {
      float gain = 1 + 0.60 * Inside.x;
      c = c * gain / (1 + c * (gain - 1));
    }

    [branch] if (Light.x > 0 && Light.z > 0 && clear > 0) {
      float3 sum = 0, wide = 0;
      // how much of the light of up to three fires gets here
      float3 fire = 1;
      [branch] if (Fires.w > 0) fire = lerp(1, tex2Dlod(FireMap, float4(t, 0, 0)).rgb, saturate(Fires.w));
      for (int i = 0; i < 12; i++) {
        [branch] if (i >= Light.z) break;
        float past = i < 1 ? fire.x : i < 2 ? fire.y : i < 3 ? fire.z : 1;
        float3 v = Lamp[i].xyz - p;
        float l = length(v), near = saturate(1 - l / max(Lamp[i].w, 1));
        sum += LampColor[i].rgb * near * near * (0.25 + 0.75 * saturate(dot(v, n) / max(l, 1))) * past;
        // the game lights things by itself as well, and knows no shadows
        c *= 1 - 0.55 * (1 - past) * smoothstep(0, 0.55, near);
        // what the walls around a lamp throw back fills the room, softly and much further than its own light. Only if the lamp can be seen
        float reach = saturate(1 - l / (Lamp[i].w * 2.4 + 250));
        wide += LampColor[i].rgb * abs(LampColor[i].a) * reach * reach * (0.75 + 0.25 * dot(v, n) / max(l, 1));
      }
      sum += wide * 0.17 * Light.y;
      // Many lamps in one room: the eye gets used to them. Without this, walls burn out and everything is orange
      sum /= 1 + 0.75 * max(sum.r, max(sum.g, sum.b));
      sum = lerp(sum, dot(sum, kLight), 0.12);
      // at night everything looks blue, but it is not: a fire shows the real color
      float night = Night();
      sum *= lerp(1, 0.40, (1 - night) * Rain.w);
      self = lerp(self, max(self.r, max(self.g, self.b)) * float3(1, 0.96, 0.9), 0.65 * night * saturate((self.b - self.r) * 4));
      float3 lit = self * sum * clear * Light.x * lerp(1, shade, 0.6);
      c = 1 - (1 - saturate(c)) * (1 - saturate(lit));
    }
  }
  // sky and land meet in the same haze, a little paler than the fog of the game
  [branch] if (Clouds.x > 0) {
    float3 way = normalize(ToWorld(Place(t, 1))), haze = Haze(way);
    if (sky) c = lerp(haze, c, smoothstep(0.0, 0.12, way.y));
    // the game has put its own color there, as strong as the fog is
    else c = max(c + (haze - Above.rgb) * FogKept(Far(d0) * length(Place(t, 1)), Sea.y, Sea.z), 0);
  }
  // mist lies low, thicker with distance, and moves slowly
  [branch] if (Weather.x > 0) {
    float3 p = Place(t, sky ? 9000 : min(Far(d0), 9000));
    float3 w = ToWorld(p) + float3(World[0].w, World[1].w, World[2].w);
    float low = exp(-max(w.y - Weather.w, 0) / 320);
    float drift = 0.65 + 0.7 * Noise(w.xz / 900 + Above.w * 0.03) * Noise(w.xz / 310 - Above.w * 0.05);
    // far away it is even, or the sky gets stripes
    drift = lerp(drift, 0.8, saturate(length(p) / 5000));
    float mist = saturate((1 - exp(-length(p) / 2600)) * low * drift * Weather.x);
    c = lerp(c, lerp(Above.rgb, float3(0.72, 0.76, 0.82) * max(Above.r, max(Above.g, Above.b)), 0.6), mist * 0.85);
  }

  // the air between here and there takes the color of the sun, most of all when looking towards it
  if (SunColor.w > 0) {
    float3 way = normalize(Place(t, 1));
    float towards = saturate(dot(way, SunWay.xyz));
    float wide = pow(towards, 4), close = pow(towards, 24);
    float air = sky ? 0.50 : lerp(1 - exp(-max(Far(d0) - 300, 0) / 16000), 0.50, FogOver(Far(d0) * length(Place(t, 1))));
    float much = saturate(air * (0.24 * wide + 0.30 * close) * SunColor.w);
    c = 1 - (1 - saturate(c)) * (1 - SunColor.rgb * much);
  }
  return float4(max(c + (Even(t / Pixel.xy) - 0.5) / 255, 0), 1);
}

// distances before water is drawn
float4 PS_Ground(float2 t : TEXCOORD0) : COLOR { float d = Raw(t); return Sky(d) ? 1000000 : Far(d); }

// Water. It is where something flat is in front of what was there before
// The sea: sharp crests and wide valleys. Each layer is bent by noise, turned and made smaller, so that nothing repeats. In cm
float Crest(float2 q, float sharp) {
  q += Noises(q).x * 2.2 - 1.1;
  float2 s = 1 - abs(sin(q)), c = abs(cos(q));
  s = lerp(s, c, s);
  return pow(saturate(1 - pow(saturate(s.x * s.y), 0.65)), sharp);
}
float SeaHeight(float2 w, float high, uniform int layers) {
  float2 q = w * 0.0033;
  float time = Above.w * 0.75, sharp = 3.6, sum = 0, much = high, small = 1;
  q.x *= 0.8;
  for (int i = 0; i < layers; i++) {
    sum += (Crest((q + time * 0.9) * small, sharp) + Crest((q - time * 0.7) * small + 41.3, sharp)) * much;
    q = float2(q.x * 1.6 - q.y * 1.2, q.x * 1.2 + q.y * 1.6);
    small *= 0.98;
    much *= 0.24;
    sharp = lerp(sharp, 1, 0.2);
  }
  return sum - high * 0.75;
}
// Lakes and rivers: a mirror that is never quite still. In cm
// least: what is smaller than this would only flicker
float LakeHeight(float2 w, float least) {
  float time = Above.w * 1.7, sum = 0, much = 5.2, size = 170;
  float2 bend = (float2(Noises(w / 420 + time * 0.031).x, Noises(w / 380 + 23.7 - time * 0.027).x) - 0.5) * 130;
  w += bend;
  for (int i = 0; i < 4; i++) {
    sum += (Noises(w / size + time * float2(0.24, 0.13)).x + Noises(float2(w.y, -w.x) / (size * 1.13) + 7.7 - time * float2(0.15, 0.21)).x - 1) * much * saturate(size / least - 0.5);
    w = float2(w.x * 0.8 - w.y * 0.6, w.x * 0.6 + w.y * 0.8) + 131.7;
    size *= 0.47;
    much *= 0.42;
  }
  return sum;
}
// people and animals: place of the feet, w: how much they stir the water
float4 Wading[8] : register(c76);
float4 PS_Water(float2 t : TEXCOORD0) : COLOR {
  float3 c = tex2D(Picture, t).rgb;
  float d = Raw(t), z = Far(d), under = Behind(t);
  // hardly any water: the ground as it was
  [branch] if (Sky(d) || under - z < 0.1 + z * 0.0004) return float4(Sky(d) ? c : tex2Dlod(Before, float4(t, 0, 0)).rgb, 1);
  float3 p = Place(t, z), n = Surface(t, Pixel.xy, z, p);
  // waterfalls stay as they are
  float is = smoothstep(0.55, 0.80, ToWorld(n).y);
  if (is <= 0) return float4(lerp(Haze(ToWorld(normalize(p))), c, Clear(z)), 1);
  float3 eye = normalize(p), w = ToWorld(p) + float3(World[0].w, World[1].w, World[2].w);

  // the sea has one height everywhere
  float sea = 1 - smoothstep(60, 160, abs(w.y - Sea.w)), above = max(World[1].w - w.y, 1), down = (under / z - 1) * above;
  float high = 21 * (1 + 0.7 * Clouds.y) * (0.04 + 0.96 * smoothstep(10, 170, down)) * sea, crest = 0;
  float3 ray = ToWorld(eye);
  [branch] if (sea > 0 && above > high * 1.3 && z < 9000) {
    // where does the look meet the waves? From above their crests down to their valleys
    float slope = max(-ray.y, 0.004), far_ = length(p), tall = high * (1 - smoothstep(4500, 9000, z));
    float from = max(far_ - tall * 1.3 / slope, far_ * 0.35), to = min(min(far_ + tall * 0.8 / slope, far_ * 1.8), far_ * max(under / z, 1)), step_ = (to - from) / 9, at = from;
    float3 e = float3(World[0].w, World[1].w, World[2].w);
    float gap = 0, last = 0;
    for (int i = 0; i < 9; i++) {
      at += step_;
      float3 s = e + ray * at;
      gap = s.y - w.y - SeaHeight(s.xz, tall, 2);
      [branch] if (gap < 0) break;
      last = gap;
    }
    // between the last two places
    at -= step_ * saturate(-gap / max(last - gap, 0.01)) * (gap < 0 ? 1 : 0);
    w = e + ray * at;
    p = eye * at;
    z = p.z;
    crest = saturate((w.y - (e.y + ray.y * far_)) / max(tall, 1) * 0.8 + 0.1);
  }
  float3 wave = 0;
  // not too small: the steps of the noise texture would show as dots
  float px = max(4, z * 0.0035), ps = max(11, z * 0.006);
  [branch] if (sea > 0) {
    // far away the waves are smaller than a pixel. They get flat, or the sea would flicker
    float tall = high * (1 - 0.75 * smoothstep(3000, 14000, z)), h = SeaHeight(w.xz, tall, 4);
    wave.xy = float2(SeaHeight(w.xz + float2(ps, 0), tall, 4) - h, SeaHeight(w.xz + float2(0, ps), tall, 4) - h) / ps;
  }
  [branch] if (sea < 1) {
    float h = LakeHeight(w.xz, z * 0.012 + 1);
    wave.xy += float2(LakeHeight(w.xz + float2(px, 0), z * 0.012 + 1) - h, LakeHeight(w.xz + float2(0, px), z * 0.012 + 1) - h) / px * (1 - sea) * saturate(1.25 - z / 6000);
  }
  if (Rain.z > 0 && z < 1500) wave.xy += Rings(w.xz) * 0.16 * Rain.z * (1 - z / 1500);
  // Rings run away from everybody who stands in it, and white water stays close to whoever moves
  float stirred = 0;
  [branch] if (z < 2500) for (int who = 0; who < 8; who++) {
    float2 way = w.xz - Wading[who].xz;
    float l = length(way), deepness = w.y - Wading[who].y;
    [branch] if (Wading[who].w > 0 && l < 260 && deepness > 2 && deepness < 190) {
      float much = Wading[who].w * saturate(deepness / 15);
      wave.xy += way / max(l, 1) * sin(l * 0.17 - Above.w * 10) * exp(-l / 80) * 0.34 * much;
      stirred = max(stirred, saturate(1 - l / (34 + 40 * much)) * saturate(much * 1.6 - 0.25));
    }
  }
  float3 bent = FromWorld(normalize(float3(-wave.x, 1, -wave.y)));

  // how much light there is. The sky of the night is almost black, but the night is not
  float day = dot(Above.rgb, float3(0.4, 0.4, 0.2)), night = Night();
  float3 air = lerp(day.xxx, Above.rgb, 0.35) + float3(0.050, 0.064, 0.098) * night;

  // the ground, moved a little by the waves, and softer the deeper it is
  float2 q = t - wave.xy * float2(0.12, 0.15) * saturate(down / 40) * saturate(500 / z);
  if (Behind(q) < z) q = t;
  float deep = max(Behind(q) - z, 0);
  float2 blur = Pixel.xy * (0.5 + 3.5 * saturate(down / 90));
  float3 below = 0;
  for (int k = 0; k < 4; k++) {
    float2 g = q + blur * float2(k < 2 ? -1 : 1, k % 2 == 0 ? -1 : 1);
    below += tex2Dlod(Before, float4(Behind(g) < z ? q : g, 0, 0)).rgb;
  }
  // wet ground is darker from the first drop on: that is what shows where the water begins
  below *= 0.25 * lerp(1, 0.62, saturate(down / 2.5));
  // light that the waves gather on the ground
  float net = Lace(w.xz * 0.55 + wave.xy * 40, Above.w * 1.6);
  below *= 1 + (smoothstep(0.45, 0.95, net) * 1.3 - 0.25) * saturate(down / 6) * exp(-down / 130) * (0.35 + 0.65 * saturate(Clouds.w));

  float3 body = float3(0.80, 1.07, 1.05) * lerp(dot(air, kLight), air, 0.4) * 0.21;
  float3 left = exp(-deep * float3(0.0062, 0.0040, 0.0042) - down * float3(0.012, 0.0055, 0.0060));
  // light in the crests
  float3 water = below * left + body * (1 + crest * 1.1 * float3(0.8, 1.15, 1.0)) * (1 - left.g);

  // the mirror: soft, and strong only at a flat angle
  float3 way = reflect(eye, bent), world = ToWorld(way);
  if (world.y < 0.05) { world.y = 0.05; way = normalize(FromWorld(normalize(world))); }
  float4 seen = Mirror(p, way, 25);
  bool open = seen.a < 0;
  float hit = saturate(seen.a);
  float3 sky = Above.rgb * lerp(1.05, 0.82, saturate(world.y * 1.6));
  float2 out_ = OnScreen(way);
  if (way.z > 0.02 && Behind(saturate(out_)) > 900000) {
    float2 rim = smoothstep(0, 0.2, out_) * smoothstep(0, 0.2, 1 - out_);
    float3 soft = 0;
    for (int i = 0; i < 5; i++) {
      float s, k;
      sincos(i * 1.2566, s, k);
      float2 there = out_ + float2(k, s) * float2(0.010, 0.020);
      soft += Behind(there) > 900000 ? tex2Dlod(Before, float4(there, 0, 0)).rgb : Above.rgb;
    }
    sky = lerp(sky, soft / 5, rim.x * rim.y * 0.8);
  }
  // in a cave there is rock where the sky should be
  float2 there = clamp(out_, 0.01, 0.99);
  float rock = Behind(there);
  if (open && way.z > 0.02 && rock < min(View.y * 0.45, Sea.z * 0.6) && Far(Raw(there)) > rock - 2 && ToWorld(Place(there, rock) - p).y > 150) {
    sky = lerp(sky, tex2Dlod(Before, float4(there, 0, 0)).rgb, 0.85);
    open = false;
    seen.rgb = sky;
  }
  float3 mirror = open ? sky : lerp(lerp(sky, seen.rgb, 0.8), seen.rgb, hit);
  // the sky of the game is a very strong blue
  mirror = lerp(dot(mirror, kLight), mirror, 0.62);
  float strong = 0.02 + lerp(0.72, 0.60, sea) * pow(1 - saturate(dot(-eye, bent)), lerp(3.6, 4.2, sea));
  water = lerp(water, mirror, strong);
  // in a cave there is less of all this
  float roomy = lerp(0.5, 1, Rain.w);
  // Looking straight down there is hardly a mirror, and still a surface can be seen: the side of each wave that is turned to the light shines
  float3 from_ = ToWorld(SunWay.xyz);
  float2 light = from_.xz / max(length(from_.xz), 0.001);
  float side = saturate(0.45 + dot(-wave.xy, light) * 3.2);
  water += air * (0.04 + 0.22 * side * side) * saturate(down / 3) * roomy;
  // lamps and fires on the waves
  [branch] if (Light.z > 0) {
    float3 lit = 0;
    for (int m = 0; m < 12; m++) {
      [branch] if (m >= Light.z) break;
      float3 v = Lamp[m].xyz - p;
      float l = length(v), near = saturate(1 - l / max(Lamp[m].w * 1.4, 1));
      lit += LampColor[m].rgb * near * near * (0.10 + 1.6 * pow(saturate(dot(way, v / max(l, 1))), 24));
    }
    water += lit * Light.x;
  }
  // the sun: a soft path of light with a few sparks
  if (open) {
    float to = saturate(dot(way, SunWay.xyz));
    water += SunColor.rgb * (pow(to, 90) * 0.16 + pow(to, 700) * 0.55) * saturate(Clouds.w) * (1 - 0.8 * Clouds.y);
  }

  // foam: at the sea lines run up to the shore and leave lace behind, and high crests break. Lakes have a thin rim
  [branch] if (z < 8000) {
    float lace = Lace(w.xz + wave.xy * 25, Above.w), away = 1 - smoothstep(2500, 8000, z), foam, wide = saturate(z / 3500) * 0.30;
    float reach = lerp(9, 60, sea), shore = saturate(1 - down / reach);
    float run = frac(Above.w * 0.11 + Noises(w.xz / 520).x * 1.5), at = lerp(reach * 1.5, 0, run);
    float line_ = saturate(1 - abs(down - at) / (reach * 0.10 + at * 0.16)) * smoothstep(0, 0.2, run) * (1 - smoothstep(0.85, 1, run)) * sea;
    // what a line has passed stays white for a while
    float wake = saturate(1 - (down - at) / (reach * 0.7)) * step(at, down) * (1 - run * 0.6) * sea;
    // near the very edge the same foam as on the sand, or a line would show between them
    float seam = sea * (1 - smoothstep(0, 9, down)) * saturate(Front(w.xz) / 5);
    foam = smoothstep(0.62 - wide - 0.36 * shore * (1 - seam * 0.7), 0.80 + wide - 0.32 * shore * (1 - seam * 0.7), lace) * shore * lerp(0.55, 1, sea);
    foam = max(foam, line_ * smoothstep(0.10, 0.42, lace));
    foam = max(foam, wake * smoothstep(0.42, 0.72, lace) * 0.75);
    foam = max(foam, smoothstep(0.74, 1.02, crest + 0.16 * (Noises(w.xz / 1900 + Above.w * 0.02).x - 0.5)) * smoothstep(0.40 - wide, 0.72 + wide, lace) * 0.70 * sea);
    // a rim that is always there, right where the water ends
    float torn = Noises(w.xz / 19 + Above.w * 0.06).x * 0.6 + Noises(w.xz / 6.3 - Above.w * 0.05).x * 0.4;
    float rim = lerp(0.7, 0.9, sea) + lerp(1.0, 4.2, sea) * torn * (0.75 + 0.25 * sin(Above.w * 0.9 + w.x / 210 + w.z / 260));
    foam = max(foam, smoothstep(rim, rim * 0.45, down) * lerp(0.50, 0.95, sea) * (0.55 + 0.45 * smoothstep(0.15, 0.5, lace)) * (1 - seam));
    foam = max(foam, stirred * smoothstep(0.30, 0.62, lace) * 1.1);
    float3 white = air * lerp(1.15, 1.60, lace) + float3(0.13, 0.145, 0.18) * night + SunColor.rgb * 0.12 * saturate(Clouds.w) * (1 - night);
    white *= roomy;
    water = lerp(water, min(white, 0.95), saturate(foam) * 0.74 * away * (0.70 + 0.30 * side));
  }
  // in the distance the fog of the game takes over
  float3 haze = Haze(ray);
  water = lerp(haze, water, Clear(z));
  return float4(max(lerp(c, water, is * saturate(Sea.x)) + (Even(t / Pixel.xy) - 0.5) / 255, 0), 1);
}

// Relief. The game has pictures of stones, but no heights. They are taken from the picture: what is brighter than its surrounding is
// higher, for small and for large things. r: height, g and b: slope
float Tone(float2 t, float lod) { return dot(tex2Dlod(Picture, float4(t, 0, lod)).rgb, float3(0.35, 0.5, 0.15)); }
float ToneWide(float2 t, float lod, float r) {
  float sum = Tone(t, lod) * 2;
  for (int i = 0; i < 8; i++) { float s, c; sincos(i * 0.7853982, s, c); sum += Tone(t + float2(c, s) * r, lod); }
  return sum / 10;
}
float Raised(float2 t) {
  // Pixel.z: the level of the picture with 256 pixels
  float all = ToneWide(t, Pixel.z + 5, 0.22), wide = ToneWide(t, Pixel.z + 3, 0.055), mid = ToneWide(t, Pixel.z + 1.5, 0.014), fine = Tone(t, Pixel.z);
  // large dark places are stains or paint more often than holes, so they hardly count
  float h = (wide - all) * 0.15 + (mid - wide) * 0.95 + (fine - mid) * 0.30;
  return saturate(0.55 + h / (all * 0.85 + 0.07) * 0.8);
}
// alpha: does it change more from left to right (above 0.5) or from top to bottom? The mean of the whole picture, in its smallest copy, says
// which way the grain of wood runs
float4 PS_Height(float2 t : TEXCOORD0) : COLOR {
  float e = 1.0 / 256, x = Raised(t + float2(e, 0)) - Raised(t - float2(e, 0)), y = Raised(t + float2(0, e)) - Raised(t - float2(0, e));
  return float4(Raised(t), saturate(0.5 + x), saturate(0.5 + y), saturate(0.5 + (abs(x) - abs(y)) * 2));
}

// Walls and ground, instead of the fixed way of Direct3D: picture x light. The place seen from the camera comes in the second coordinate
// depth in cm, distance where it ends
// This kind of shader has only 32 registers, so it uses the first three once more
#define Relief Pixel
#define ReliefSun Amount
#define ReliefLamp More
// which way is up, seen from the camera
#define ReliefUp View
// how many pixels the height map has
float4 HeightSize : register(c62);
// the crown of a tree: middle and radius, seen from the camera. y: a number of its own
float4 Crown : register(c72);
float4 CrownOwn : register(c73);
// Beams are much darker than the plaster between them. 1 = a beam
float BeamAt(float2 q, float lod, float mean) { return smoothstep(0.92, 0.66, dot(tex2Dlod(Picture, float4(q, 0, lod)).rgb, kLight) / mean); }
float4 ReliefColor(float4 light, float2 uv, float3 p, float3 round_, uniform bool fast) {
  light.rgb = Golden(light.rgb);
  bool beams = false;
  if (fast) beams = Detail.w > 0.5;
  float2 ux = ddx(uv), uy = ddy(uv);
  float3 px = ddx(p), py = ddy(p), n = cross(px, py);
  n = normalize(n);
  if (dot(n, p) > 0) n = -n;
  // how the picture runs over the surface: pictures per cm in both of its directions
  float3 a = cross(py, n), b = cross(n, px);
  float det = dot(px, a);
  det = abs(det) < 1e-9 ? 1e-9 : det;
  float3 gu = (a * ux.x + b * uy.x) / det, gv = (a * ux.y + b * uy.y) / det;
  float away = length(p);
  float3 v = p / away;
  float into = max(-dot(v, n), 0.30), steep = saturate(1.25 - abs(dot(n, ReliefUp.xyz)) * 1.6), most_ = Relief.x * (1 + 0.35 * steep * saturate(Relief.x * 0.4)) * (beams ? 2.0 : 1), deep = most_ * saturate((1 - away / (Relief.y * (1 + steep))) * 2);
  // Close to a wall one pixel of the height map covers many of the screen, and it would look like melted wax
  float drawn = 1;
  if (fast) { drawn = lerp(0.30, 1, saturate(max(length(ux), length(uy)) * HeightSize.x * 1.6)); deep *= drawn; }
  if (fast) {
    // most of the picture is too far away for depth: the plain texture and a little gloss
    [branch] if (deep <= 0.001) {
      float4 c = tex2Dgrad(Picture, uv, ux, uy);
      float r = tex2Dgrad(Soft, uv, ux, uy).r;
      n = dot(round_, round_) > 0.25 ? normalize(round_) : n;
      float3 toLamp = ReliefLamp.xyz - p;
      float far_ = length(toLamp), lamp = saturate(1 - far_ / ReliefLamp.w);
      toLamp /= max(far_, 1);
      float most = max(c.r, max(c.g, c.b)), grey = saturate(1 - (most - min(c.r, min(c.g, c.b))) / max(most, 0.05) * 3.2);
      float gloss = Relief.z * (0.04 + 0.60 * grey * saturate(most * 2.4 - 0.45) * saturate(r * 1.6 - 0.3)) + Relief.w * 0.45;
      float shine = pow(saturate(dot(n, normalize(ReliefSun.xyz - v))), 26) * ReliefSun.w + pow(saturate(dot(n, normalize(toLamp - v))), 22) * lamp * 1.5;
      c.rgb = c.rgb * light.rgb + light.rgb * shine * gloss * (0.35 + 0.65 * r);
      c.a *= light.a;
      return c;
    }
  }
  float3 along = (v + n * dot(-v, n)) / into;
  float2 slide = float2(dot(gu, along), dot(gv, along)) * deep;

  // follow the ray until it is below the surface. It begins above the middle, so that neighbours fit together
  const int STEPS = 14;
  // as many steps as there are pixels of the height map on the way. A wall that is seen from the front needs three of them
  float steps = STEPS, lod = 0;
  if (fast) {
    lod = max(0, log2(max(length(ux), length(uy)) * HeightSize.x));
    steps = clamp(ceil(length(slide) * HeightSize.x / exp2(lod) * 0.8), 3, STEPS);
  }
  float beamLod = lod + 1.7, plaster = 1;
  if (fast) { [branch] if (beams) { plaster = max(dot(tex2Dlod(Picture, float4(uv, 0, 12)).rgb, kLight), 0.02); steps = STEPS; } }
  float2 q = uv - slide * 0.5, qs = slide / steps, best = q;
  float level = 1, before = 0, open = 1;
  for (int i = 0; i < STEPS; i++) {
    float h = fast ? tex2Dlod(Soft, float4(q, 0, lod)).r : tex2Dgrad(Soft, q, ux, uy).r;
    if (fast) { [branch] if (beams) h = BeamAt(q, beamLod, plaster); }
    float under = h - level;
    // the crossing lies between this step and the one before
    float k = saturate(under / max(under + before, 0.0001));
    float hit = open * step(0, under);
    best = lerp(best, q - qs * k, hit);
    open *= 1 - step(0, under);
    before = max(level - h, 0);
    level -= 1.0 / steps;
    q += qs;
    if (fast) { [branch] if (open < 0.5 || i + 1.5 > steps) break; }
  }
  best = lerp(best, q, open);
  float4 c = tex2Dgrad(Picture, best, ux, uy), r = tex2Dgrad(Soft, best, ux, uy);
  if (fast) {
    [branch] if (beams) {
      float x = 1.5 / HeightSize.x;
      r.r = BeamAt(best, beamLod, plaster);
      r.g = 0.5 + 0.6 * (BeamAt(best + float2(x, 0), beamLod, plaster) - BeamAt(best - float2(x, 0), beamLod, plaster));
      r.b = 0.5 + 0.6 * (BeamAt(best + float2(0, x), beamLod, plaster) - BeamAt(best - float2(0, x), beamLod, plaster));
    }
  }

  float part = deep / max(most_ * drawn, 0.001);
  // slope of the height per cm. The table holds the difference over 2 / 256 of a picture
  // models bring round normals. Those of the world are flat
  n = dot(round_, round_) > 0.25 ? normalize(round_) : n;
  float3 bent = normalize(n - (gu * (r.g - 0.5) + gv * (r.b - 0.5)) * 100 * most_ * (0.55 + 0.20 * steep) * part * lerp(1, drawn, 0.6));
  float3 toLamp = ReliefLamp.xyz - p;
  float far_ = length(toLamp), lamp = saturate(1 - far_ / ReliefLamp.w);
  toLamp /= max(far_, 1);
  float change = (dot(bent, ReliefSun.xyz) - dot(n, ReliefSun.xyz)) * ReliefSun.w * 0.75 + (dot(bent, toLamp) - dot(n, toLamp)) * lamp * 1.1;
  // without any light from the side: the camera itself, so that something remains
  change += (dot(bent, -v) - dot(n, -v)) * 0.35;

  // a little shadow behind what is high, as seen from the light
  float3 to = ReliefSun.xyz * ReliefSun.w * 0.7 + toLamp * lamp;
  float up = max(dot(to, n), 0.25);
  float3 side = (to - n * dot(to, n)) / up;
  float2 ls = float2(dot(gu, side), dot(gv, side)) * deep * 0.5;
  float dark = 0;
  if (fast) { [branch] if (up > 0 && saturate(ReliefSun.w * 0.7 + lamp) > 0.05) for (int m = 1; m < 4; m++) dark = max(dark, (beams ? BeamAt(best + ls * m / 3, beamLod, plaster) : tex2Dlod(Soft, float4(best + ls * m / 3, 0, lod)).r) - r.r - m * 0.167); }
  // plaster is not dark because it lies deeper
  if (beams) r.r = 0.6;
  else for (int j = 1; j < 5; j++) dark = max(dark, tex2Dgrad(Soft, best + ls * j / 4, ux, uy).r - r.r - j * 0.125);
  float strong = saturate(ReliefSun.w * 0.7 + lamp);
  float hollow = 1 - (1 - smoothstep(0.15, 0.62, r.r)) * 0.16 * part * saturate(Relief.x * 0.6);
  // near things: the picture has no more to show, so its heights are used once more, much smaller
  float fine = 0;
  if (fast) {
    // surfaces from close by have a grain of their own: 64 cm for each picture, and once more much finer
    float near = saturate(1.3 - away / 700) * Detail.x;
    [branch] if (near > 0) {
      float2 dq, dx, dy;
      float3 side = gu / max(length(gu), 1e-6), up_ = gv / max(length(gv), 1e-6);
      if (Detail.y > 1.5) {
        // whole powers of two, or the picture would slide when the camera moves
        float k = exp2(clamp(floor(-log2(max(length(gu), 1e-5) * 64) + 0.5), -3, 6));
        dq = best * k; dx = ux * k; dy = uy * k;
        if (tex2Dlod(Soft, float4(0.5, 0.5, 0, 12)).a > 0.5) { dq = dq.yx; dx = dx.yx; dy = dy.yx; float3 s = side; side = up_; up_ = s; }
      }
      else if (Detail.y > 0.5) {
        // on the plane that is closest to the wall
        float3 w = ToWorld(p) + float3(World[0].w, World[1].w, World[2].w), wn = abs(ToWorld(n)), wx = ToWorld(px), wy = ToWorld(py);
        if (wn.y > max(wn.x, wn.z)) { dq = w.xz; dx = wx.xz; dy = wy.xz; side = FromWorld(float3(1, 0, 0)); up_ = FromWorld(float3(0, 0, 1)); }
        else if (wn.x > wn.z) { dq = w.zy; dx = wx.zy; dy = wy.zy; side = FromWorld(float3(0, 0, 1)); up_ = FromWorld(float3(0, 1, 0)); }
        else { dq = w.xy; dx = wx.xy; dy = wy.xy; side = FromWorld(float3(1, 0, 0)); up_ = FromWorld(float3(0, 1, 0)); }
        dq /= 64; dx /= 64; dy /= 64;
      }
      else { dq = best * 5; dx = ux * 5; dy = uy * 5; }
      float4 g = tex2Dgrad(DetailMap, dq, dx, dy), g2 = tex2Dgrad(DetailMap, dq * 3.7 + 0.37, dx * 3.7, dy * 3.7);
      float close = saturate(1.6 - away / 170) * 0.7;
      float3 turned = side * ((g.r - 0.5) + (g2.r - 0.5) * close) + up_ * ((g.g - 0.5) + (g2.g - 0.5) * close);
      float3 finer = normalize(bent + turned * 0.65 * near);
      change += ((dot(finer, ReliefSun.xyz) - dot(bent, ReliefSun.xyz)) * ReliefSun.w * 0.75 + (dot(finer, toLamp) - dot(bent, toLamp)) * lamp * 1.1 + (dot(finer, -v) - dot(bent, -v)) * 0.45);
      bent = finer;
      fine = ((g.a - 0.5) * 1.15 + (g2.a - 0.5) * 0.8 * close) * near;
    }
  }
  // gloss. Metal and stone are grey, and skin and cloth are not
  float most = max(c.r, max(c.g, c.b)), grey = saturate(1 - (most - min(c.r, min(c.g, c.b))) / max(most, 0.05) * 3.2);
  float gloss = Relief.z * (0.04 + 0.60 * grey * saturate(most * 2.4 - 0.45) * saturate(r.r * 1.6 - 0.3)) + Relief.w * 0.45;
  float shine = pow(saturate(dot(bent, normalize(ReliefSun.xyz - v))), 26) * ReliefSun.w + pow(saturate(dot(bent, normalize(toLamp - v))), 22) * lamp * 1.5;
  // pictures of ground are often pale and flat. What lies deeper gets darker, what is high a little brighter
  c.rgb *= 1 + (r.r - 0.55) * 0.22 * part * saturate(Relief.x * 0.6);
  c.rgb *= light.rgb * clamp(1 + change, 0.62, 1.40) * (1 - saturate(dark * 2.6) * 0.5 * strong * part) * hollow * (1 + fine);
  c.rgb += light.rgb * shine * gloss * (0.35 + 0.65 * r.r);
  c.a *= light.a;
  return c;
}
float4 PS_Relief(float4 light : COLOR0, float2 uv : TEXCOORD0, float3 p : TEXCOORD1, float3 round_ : TEXCOORD2) : COLOR { return ReliefColor(light, uv, p, round_, false); }
// The same with real branches. That kind of shader has to add the fog by itself. rgb: its color, a: is there any. Then: begin, end, 1 = it counts the way and not only the depth
float4 FogColor : register(c60);
float4 FogRange : register(c61);
float4 PS_ReliefFast(float4 light : COLOR0, float2 uv : TEXCOORD0, float3 p : TEXCOORD1, float3 round_ : TEXCOORD2) : COLOR {
  float4 c = ReliefColor(light, uv, p, round_, true);
  c.rgb = lerp(saturate(c.rgb), FogColor.rgb, FogColor.a * FogKept(FogRange.z > 0.5 ? length(p) : p.z, FogRange.x, FogRange.y));
  return c;
}

#ifdef VERTEX
// ================================================================ plants of the game
// the place of the root, w: height, 0 = leaves that are a part of the world, and nobody knows of which tree
float4 PlantAt : register(c150);
// strength of the wind, how far leaves move, 1 = a tree
float4 PlantHow : register(c151);
// from the plant to the camera, and to the screen
float4 PlantView[3] : register(c152);
float4 PlantScreen[4] : register(c155);
float4 PlantDark : register(c159);
// direction and kind (1 = a direction, 0 = a place, -1 = none), color and range, how it fades
float4 PlantLight[12] : register(c160);
float3 Blown(float3 w) {
  float t = Above.w, g = Gust(w.xz) * PlantHow.x, more = 1 + saturate((length(w - float3(World[0].w, World[1].w, World[2].w)) - 2200) / 3500) * 0.8;
  float3 way = float3(kWind.x, 0, kWind.y), across = float3(-kWind.y, 0, kWind.x);
  // Branches: what is close together moves together. The rhythm is the same everywhere and only its beginning differs a little from place to
  // place: with a rhythm of its own for each leaf, neighbours would drift apart, and the crown would breathe
  float part = InSpace(w / 950), other = InSpace(w.zyx / 800 + 19), front = dot(w.xz, kWind) * 0.0021;
  float slow = sin(t * 1.35 - front + part * 3.2) * 0.75 + sin(t * 2.17 - front * 1.6 + part * 4) * 0.25, quick = sin(t * 2.73 - front * 1.3 + other * 3.6);
  // leaves tremble
  float3 leaf = float3(sin(t * 9.1 + dot(w, float3(0.021, 0.017, 0.019))), 0.4 * sin(t * 10.7 + dot(w, float3(0.015, 0.024, 0.020))), sin(t * 9.9 + dot(w, float3(0.018, 0.020, 0.016))));
  float3 move = 0;
  if (PlantHow.z > 0.5) {
    float out_ = 1, high = 0;
    if (PlantAt.w > 0) {
      high = max(w.y - PlantAt.y, 0);
      // near the trunk nothing moves by itself
      out_ = saturate(length(w.xz - PlantAt.xz) / 220) * saturate(high / 250);
      // the trunk: leans with the gust, and swings back
      float bend = high / 1000, lean = 7 * g + 5 * g * sin(t * 1.55 + PlantAt.x * 0.01);
      move += way * lean * bend * bend * 1.6;
    }
    move += (way * (0.55 + slow) * 9 + across * quick * 3.5 + float3(0, slow * 2.2, 0)) * g * out_ * more * PlantHow.y;
    move += leaf * 0.9 * (0.3 + 0.7 * g) * saturate(out_ * 2) * PlantHow.y;
  }
  else {
    // bushes, ferns, reeds: the higher, the more. They stand on the ground
    float high = saturate((w.y - PlantAt.y) / max(PlantAt.w, 1)), much = high * high * min(PlantAt.w, 260);
    move += (way * (0.55 * g + 0.40 * g * slow) + across * 0.20 * g * quick) * much * 0.17 * PlantHow.y + leaf * 0.9 * high * (0.3 + g) * PlantHow.y;
    move.y -= length(move.xz) * 0.22 * high;
    // whoever goes through pushes them aside
    [unroll] for (int i = 0; i < 8; i++) {
      float2 d = w.xz - Feet[i].xz;
      float l = length(d), reach = Feet[i].w * 1.35 + 25, near_ = Feet[i].w > 1 ? saturate(1 - l / reach) * step(abs(w.y - Feet[i].y - 90), 170) : 0;
      move.xz += d / max(l, 1) * near_ * high * 46;
      move.y -= near_ * high * 14;
    }
  }
  return move;
}
// how thick the leaves are around here. A crown is made of masses of leaves with air between them
float Leaves(float3 w) { return InSpace(w / 330) * 0.68 + InSpace(w.zxy / 125 + 5) * 0.32; }
void Plant(float3 at, out float4 o, out float3 p, out float4 mass) {
  float3 eye = float3(World[0].w, World[1].w, World[2].w);
  p = float3(dot(PlantView[0], float4(at, 1)), dot(PlantView[1], float4(at, 1)), dot(PlantView[2], float4(at, 1)));
  float3 w = ToWorld(p) + eye, sun = normalize(ToWorld(SunWay.xyz) + float3(0, 0.0001, 0));
  // less leaves towards the sun: it shines on them. + 1: 0 means that nobody has filled this in
  float here = Leaves(w);
  mass = float4(1 + saturate(0.5 + (here - Leaves(w + sun * 135)) * 2.3), saturate(0.5 + (here - Leaves(w + float3(0, 130, 0))) * 2.3), here, 0);
  p = FromWorld(w + Blown(w) - eye);
  // what hangs on a wall has to stay in front of it
  if (PlantHow.y < 0.5) p *= 1 - 11 / max(length(p), 40);
  float4 v = float4(p, 1);
  o = float4(dot(PlantScreen[0], v), dot(PlantScreen[1], v), dot(PlantScreen[2], v), dot(PlantScreen[3], v));
}
// things that stand in the world: with a direction for each corner, and the light of Direct3D
void VS_Plant(float4 at : POSITION, float3 turned : NORMAL, float2 u : TEXCOORD0, out float4 o : POSITION, out float4 light : COLOR0, out float2 uv : TEXCOORD0, out float3 p : TEXCOORD1, out float3 n : TEXCOORD2, out float4 mass : TEXCOORD3) {
  Plant(at.xyz, o, p, mass);
  n = normalize(float3(dot(PlantView[0].xyz, turned), dot(PlantView[1].xyz, turned), dot(PlantView[2].xyz, turned)));
  float3 sum = PlantDark.rgb;
  [unroll] for (int i = 0; i < 4; i++) {
    float4 a = PlantLight[i * 3], b = PlantLight[i * 3 + 1], c = PlantLight[i * 3 + 2];
    float3 to = a.w > 0.5 ? -a.xyz : a.xyz - p;
    float l = max(length(to), 0.01), fade = a.w > 0.5 ? 1 : a.w > -0.5 ? step(l, b.w) / max(c.x + c.y * l + c.z * l * l, 0.0001) : 0;
    float d = dot(n, to / l);
    // a leaf lets light through: its back is not black
    sum += b.rgb * fade * lerp(max(d, 0), 0.38 + 0.42 * max(d, 0) + 0.16 * abs(d), PlantHow.w);
  }
  light = float4(max(saturate(sum), GrassLight[1].rgb * (PlantHow.z > 0.5 ? 0.38 : 0.62)), PlantDark.w);
  uv = u;
}
// leaves of the world itself: their light is in the corners
void VS_WorldLeaf(float4 at : POSITION, float4 color : COLOR0, float2 u : TEXCOORD0, out float4 o : POSITION, out float4 light : COLOR0, out float2 uv : TEXCOORD0, out float3 p : TEXCOORD1, out float3 n : TEXCOORD2, out float4 mass : TEXCOORD3) {
  Plant(at.xyz, o, p, mass);
  n = 0;
  light = float4(max(color.rgb, GrassLight[1].rgb * 0.40), color.a);
  uv = u;
}
#endif

// Leaves and grasses of the game, everything with holes. The sun behind them shines through
float4 PS_Leaf(float4 light : COLOR0, float2 uv : TEXCOORD0, float3 p : TEXCOORD1, float4 mass : TEXCOORD3, float2 at : VPOS) : COLOR {
  float4 c = tex2D(Picture, uv);
  // a card that is seen from its edge is a smear
  float3 card = cross(ddx(p), ddy(p));
  float facing = abs(dot(card, p)) / max(length(card) * length(p), 1e-9);
  float3 v = normalize(p), base = c.rgb * light.rgb;
  // only what is green or yellow, not chains and fences
  float leaf = saturate((c.g - max(c.b, c.r * 0.80)) * 9), to = saturate(dot(v, ReliefSun.xyz));
  base *= 1 + leaf * ReliefSun.w * (0.10 + 0.70 * to * to * to) * float3(1.04, 1.08, 0.86);
  base = lerp(base, dot(base, kLight), 0.20 * leaf);
  // even needles in the shade get some light from the sky
  if (mass.x > 0.5) base = max(base, c.rgb * dot(light.rgb, kLight) * 0.55 + c.rgb * 0.05);
  if (mass.x > 0.5) {
    // masses of leaves: bright where the sun gets to them, dark behind each other and below
    float lit = mass.x - 1, day = saturate(ReliefSun.w * 1.5);
    base *= lerp(1, lerp(lerp(0.76, 1.24, lit), lerp(0.60, 1.85, lit), day) * lerp(0.78, 1.22, mass.y), leaf);
    base *= lerp(1, lerp(float3(0.90, 1.0, 1.06), float3(1.12, 1.04, 0.82), lit), leaf * day);
    c.a *= lerp(1, smoothstep(0.10, 0.30, facing), saturate(length(p) / 300) * leaf);
  }
  base = saturate(base);
  float fogged = FogColor.a * FogKept(FogRange.z > 0.5 ? length(p) : p.z, FogRange.x, FogRange.y);
  // FogColor.a * FogKept(FogRange.z > 0.5 ? length(p) : p.z, FogRange.x, FogRange.y));
  // A crown is a ball of leaves and no wallpaper: dark inside and below, bright where the sun gets to it. And no tree has the color of the next
  [branch] if (Crown.w > 0) {
    float3 o = p - Crown.xyz;
    float far_ = length(o), r = saturate(far_ / Crown.w), day = saturate(ReliefSun.w * 1.5);
    o /= max(far_, 1);
    float turned = saturate(dot(o, ReliefSun.xyz) * 0.6 + 0.4), below = saturate(-dot(o, ReliefUp.xyz));
    base *= lerp(1, lerp(0.66, 1.18, r * r) * lerp(1, lerp(0.70, 1.32, turned), day) * lerp(1, 0.78, below), 0.4 + 0.6 * leaf);
    base *= lerp(1, lerp(float3(1.10, 0.98, 0.90), float3(0.90, 1.02, 1.00), CrownOwn.x), leaf);
  }
  base = lerp(saturate(base), FogColor.rgb, fogged);
  // the game cuts at one value of alpha. With noise around it, and the mean of many pictures, the edge gets soft
  return float4(base, saturate(c.a * light.a + (Even(at) - 0.5) * 0.45 * Frame.y * Detail.z));
}

// Walls of caves and houses have a map with their light. Its coordinates come first, and the light that moves is added to it
sampler LightMap : register(s2);
float4 PS_ReliefLit(float4 light : COLOR0, float2 lit : TEXCOORD0, float2 uv : TEXCOORD1, float3 p : TEXCOORD2) : COLOR {
  float4 all = float4(saturate(tex2D(LightMap, lit).rgb + light.rgb), 1);
  float4 c = ReliefColor(all, uv, p, 0, true);
  c.rgb = lerp(saturate(c.rgb), FogColor.rgb, FogColor.a * FogKept(FogRange.z > 0.5 ? length(p) : p.z, FogRange.x, FogRange.y));
  return float4(c.rgb, 1);
}

float4 PS_Shade(float2 t : TEXCOORD0) : COLOR { return float4(tex2D(Picture, t).aaa * 0.7 + tex2D(Picture, t).rgb, 1); }

// Little things that shine. x: which kind, y: how strong, z: size of a pixel
float4 SparkSet : register(c49);
float4 SparkKind : register(c66);
float Sin01(float a) { return 0.5 + 0.5 * sin(a); }
void VS_Spark(float2 k : POSITION, float4 seed : TEXCOORD0, float3 root : TEXCOORD1, out float4 o : POSITION, out float4 t : TEXCOORD0, out float4 color : TEXCOORD1, out float4 at : TEXCOORD2) {
  float3 eye = float3(World[0].w, World[1].w, World[2].w), p = 0, w = 0;
  float time = Above.w, size = 0;
  color = 0;
  if (SparkSet.x < 0.5) {
    // each card belongs to one lamp. A flame sends sparks up, magic has glitter around it
    float which = floor(seed.x * 12);
    float4 lamp = 0, shine = 0;
    for (int i = 0; i < 12; i++) { float is = i == which; lamp += Lamp[i] * is; shine += LampColor[i] * is; }
    float there = which < Light.z && shine.a > 0.05, fire = lamp.w > 0;
    lamp.w = abs(lamp.w);
    float own = frac(seed.x * 12);
    if (fire > 0.5) {
      float life = frac(time * (0.22 + 0.25 * seed.y) + seed.z), big = saturate(lamp.w / 850) * (lamp.w < 700 ? 0.6 : 1);
      float turn = seed.w * 6.28 + time * (1.5 + 2 * own) + life * 5, out_ = (5 + 24 * life * (0.4 + own)) * big;
      w = float3(cos(turn) * out_ + 13 * sin(time * 0.7 + seed.y * 9) * life, -38 * big + life * (60 + 95 * own) * big, sin(turn) * out_);
      size = (0.55 + 0.75 * seed.y) * (1 - life * 0.6);
      // yellow, then red, then gone. Not every spark is there all the time
      color.rgb = lerp(float3(1.0, 0.72, 0.30), float3(1.0, 0.22, 0.04), saturate(life * 1.5)) * smoothstep(0, 0.08, life) * (1 - smoothstep(0.55, 1, life));
      color.rgb *= (0.55 + 0.45 * sin(time * 23 + seed.w * 60)) * step(own, (0.15 + 0.40 * big) * lerp(0.4, 1, Night())) * step(0.3, big) * 1.7;
    } else {
      float turn = seed.w * 6.28 + time * (0.35 + 0.5 * own) * (seed.y > 0.5 ? 1 : -1), high = (seed.z - 0.5) * 2;
      float far_ = (12 + 75 * seed.y) * (0.75 + 0.25 * sin(time * 0.8 + seed.z * 20));
      w = float3(cos(turn) * far_, high * 55 + 9 * sin(time * 1.1 + seed.x * 80), sin(turn) * far_);
      size = 0.5 + 0.6 * own;
      color.rgb = shine.rgb / max(max(shine.r, shine.g), max(shine.b, 0.01)) * pow(Sin01(time * (2 + 3 * own) + seed.w * 40), 3) * 1.1;
      color.rgb = lerp(color.rgb, max(color.r, max(color.g, color.b)), 0.25);
    }
    color.rgb *= there * SparkSet.y * saturate(shine.a * 1.5) * saturate(1.6 - lamp.z / 1600);
    p = lamp.xyz + FromWorld(w);
  } else if (SparkSet.x < 1.5) {
    // dust fills a box around the camera that moves along without being seen: what leaves on one side comes back on the other
    float3 box = float3(760, 460, 760), drift = float3(6 * time + 14 * sin(time * 0.21 + seed.w * 6), -2.2 * time + 10 * sin(time * 0.33 + seed.x * 6), 4 * time + 14 * sin(time * 0.17 + seed.y * 6));
    w = (frac(seed.xyz + (drift - eye) / box) - 0.5) * box;
    p = FromWorld(w);
    float3 lit = 0;
    for (int i = 0; i < 12; i++) {
      float l = length(Lamp[i].xyz - p), near = saturate(1 - l / max(Lamp[i].w * 0.95, 1));
      lit += LampColor[i].rgb * (i < Light.z) * saturate(LampColor[i].a * 2) * near * near;
    }
    size = 0.22 + 0.30 * seed.w;
    // a grain turns, and flashes when its flat side looks here
    float flash = 0.30 + 0.9 * pow(Sin01(time * (0.9 + 1.7 * seed.w) + seed.z * 50), 6), rim = saturate((0.5 - max(abs(w.x) / box.x, abs(w.z) / box.z)) * 8) * saturate((0.5 - abs(w.y) / box.y) * 8);
    color.rgb = lit * flash * rim * saturate((p.z - 25) / 40) * SparkSet.y * 2.6;
    // sunbeams: how much sun there is the pixel finds out
    float to = saturate(dot(normalize(p), SunWay.xyz));
    color.a = flash * rim * saturate((p.z - 25) / 40) * SparkSet.y * (0.10 + 0.9 * to * to * to) * 0.55;
  } else {
    // each firefly has a place on the ground of the forest and stays close to it, high enough for a slope
    float2 way = float2(sin(time * 0.31 + seed.x * 40) * 34 + sin(time * 0.83 + seed.y * 30) * 14, cos(time * 0.27 + seed.z * 40) * 34 + cos(time * 0.71 + seed.w * 30) * 14);
    w = root + float3(way.x, 70 + 120 * seed.z + 12 * sin(time * 0.9 + seed.w * 20), way.y) - eye;
    p = FromWorld(w);
    float blink = pow(Sin01(time * (0.8 + 0.7 * seed.w) + seed.x * 60), 2) * saturate((3000 - length(w)) / 600);
    color.rgb = float3(0.72, 1.0, 0.30) * blink * SparkSet.y;
    size = SparkSet.x < 2.5 ? 130 : 1.6;
  }
  // never smaller than a pixel: less bright instead
  float pixel = p.z * View.w * SparkSet.z * 0.75, wide = max(size, pixel);
  float thin = size / wide;
  color *= thin * thin * 0.6 + thin * 0.4;
  // room for the halo
  float grow = SparkSet.x < 1.5 ? 4 : SparkSet.x < 2.5 ? 1 : 11;
  float gone = p.z < 12 || color.r + color.g + color.b + color.a < 0.004;
  p.xy += k * wide * grow;
  o = gone ? float4(0, 0, -2, 1) : float4(p.x / View.z, p.y / View.w, p.z * 0.5, p.z);
  t = float4(k, grow, size);
  at = float4(p, 0);
}
float4 PS_Spark(float4 t : TEXCOORD0, float4 color : TEXCOORD1, float4 at : TEXCOORD2) : COLOR {
  float2 s = OnScreen(at.xyz);
  float d = tex2Dlod(Depth, float4(s, 0, 0)).r, z = Sky(d) ? 1e6 : Far(d);
  float r = length(t.xy);
  clip(1 - r);
  [branch] if (SparkKind.x > 1.5 && SparkKind.x < 2.5) {
    // the light of a firefly on the ground: by the way from the place there to the firefly
    float3 there = Place(s, min(z, 1e5)), mid = float3(at.xy - t.xy * t.w, at.z);
    float near = saturate(1 - length(there - mid) / t.w);
    return float4(color.rgb * near * near * 5, 0);
  }
  // behind something: gone, and softly
  float seen = saturate((z - at.z) / 6);
  float core = saturate(1.35 - r * t.z), halo = pow(1 - r, 3) * 0.22;
  // a firefly glows, it does not only shine
  if (SparkKind.x > 2.5) halo = pow(1 - r, 3) * 0.5;
  float3 c = color.rgb;
  [branch] if (SparkKind.x > 0.5 && SparkKind.x < 1.5 && color.a > 0.002 && ShadowSet.x > 0) {
    // dust in the sun, but not in the shade
    float4 w = float4(ToWorld(at.xyz) + float3(World[0].w, World[1].w, World[2].w), 1);
    float3 m = float3(dot(ShadowNear[0], w), dot(ShadowNear[1], w), dot(ShadowNear[2], w));
    float sun = step(m.z - 0.0003, tex2Dlod(NearMap, float4(m.x * 0.5 + 0.5, 0.5 - m.y * 0.5, 0, 0)).r) * (max(abs(m.x), abs(m.y)) < 1);
    c += SunColor.rgb * color.a * sun * saturate(ShadowSet.x);
  }
  return float4(c * (core * core + halo) * seen, 0);
}

// Light in the air. How much of a lamp's light the dust along the look sends to the eye can be written down exactly, without steps:
// the look goes past the lamp, and the closer it gets, the more there is. It ends where the wall is, so pillars stand in front of the glow
float4 PS_Air(float2 t : TEXCOORD0) : COLOR {
  float d = Raw(t);
  float3 way = Place(t, 1);
  float far_ = (Sky(d) ? 30000 : Far(d)) * length(way), time = Above.w;
  way = normalize(way);
  float3 sum = 0;
  float heat = 0;
  for (int i = 0; i < 12; i++) {
    [branch] if (i >= Light.z) break;
    float3 to = Lamp[i].xyz;
    float reach = Lamp[i].w * 1.25, along = dot(to, way), past = sqrt(max(dot(to, to) - along * along, 0));
    // hot air rises above fires: a column that gets wider
    [branch] if (LampColor[i].a > 0.05 && LampColor[i].r > LampColor[i].b * 2 && Lamp[i].w > 450 && along > 40 && far_ > along - 20) {
      float3 from_ = ToWorld(way * along - to);
      float up = from_.y + 25, wide = length(from_.xz) / (22 + max(up, 0) * 0.16);
      heat += exp(-wide * wide) * smoothstep(0, 25, up) * (1 - smoothstep(60, 190, up)) * LampColor[i].a * saturate(260 / along) * smoothstep(120, 320, along);
    }
    [branch] if (past < reach && LampColor[i].a > 0.01) {
      // only the part of the way that is within reach of the lamp
      float half_ = sqrt(reach * reach - past * past), from = max(along - half_, 0), end = min(along + half_, far_);
      [branch] if (end > from) {
        float h = past + 38, much = (atan((end - along) / h) - atan((from - along) / h)) / h, rim = 1 - past / reach;
        // smoke and dust are not even, and rise slowly
        float3 a = ToWorld(way * lerp(from, end, 0.35)) + float3(World[0].w, World[1].w, World[2].w), b = ToWorld(way * lerp(from, end, 0.70)) + float3(World[0].w, World[1].w, World[2].w);
        float dust = Noises(float2(a.x + a.z * 0.6, a.y - time * 13) / 85).x * 0.5 + Noises(float2(b.z - b.x * 0.5, b.y - time * 9) / 48 + 7.3).x * 0.3 + Noises(float2(b.x - b.z * 0.3, a.y - time * 17) / 23 + 3.1).x * 0.2;
        sum += LampColor[i].rgb * LampColor[i].a * much * rim * rim * (0.35 + 1.3 * dust);
      }
    }
  }
  // Beams of the sun: the look goes through the air in steps, and each step asks the shadow maps whether the sun gets there
  float3 beams = 0;
  [branch] if (ShadowSet.x > 0 && ShadowSet.y > 0) {
    float3 eye = float3(World[0].w, World[1].w, World[2].w), w = ToWorld(way);
    float end = min(far_, 5200), seen = 0, full = 0, turn = Even(t / Pixel.xy);
    for (int k = 0; k < 24; k++) {
      // close together near the camera
      float s = (k + turn) / 24, at = end * s * s, step_ = end * (2 * s) / 24;
      float4 q = float4(eye + w * at, 1);
      float3 m = float3(dot(ShadowNear[0], q), dot(ShadowNear[1], q), dot(ShadowNear[2], q));
      float open;
      [branch] if (max(abs(m.x), abs(m.y)) < 0.98) open = step(m.z - 0.0004, tex2Dlod(NearMap, float4(m.x * 0.5 + 0.5, 0.5 - m.y * 0.5, 0, 0)).r);
      else {
        float3 f = float3(dot(ShadowFar[0], q), dot(ShadowFar[1], q), dot(ShadowFar[2], q));
        open = max(abs(f.x), abs(f.y)) < 0.98 ? step(f.z - 0.0010, tex2Dlod(FarMap, float4(f.x * 0.5 + 0.5, 0.5 - f.y * 0.5, 0, 0)).r) : 1;
      }
      // the air is thicker near the ground and never even
      float thick = (0.35 + 0.65 * exp(-max(q.y - Weather.w, 0) / 700)) * (0.80 + 0.40 * Noises(float2(q.x + q.y * 0.7, q.z - q.y * 0.4) / 420 + time * 0.012).x);
      float part = thick * step_ * exp(-at / 4200);
      full += part;
      seen += open * part;
    }
    // forward: most of the light goes on in the direction that it had
    float to = dot(way, SunWay.xyz), g = 0.74, phase = (1 - g * g) / pow(max(1 + g * g - 2 * g * to, 0.01), 1.5) * 0.25;
    beams = lerp(dot(SunColor.rgb, kLight), SunColor.rgb, 0.6) * seen / 5200 * min(phase, 0.55) * 0.55 * smoothstep(-0.15, 0.75, to) * lerp(0.10, 1, saturate(4 * seen / max(full, 1) * (1 - seen / max(full, 1)))) * ShadowSet.y * saturate(ShadowSet.x) * (1 - 0.8 * Clouds.y);
  }
  // by day the glow drowns in the light. In rain there is more to shine on
  float day = saturate(dot(Above.rgb, float3(0.4, 0.4, 0.2)) * 2.2) * Rain.w;
  sum *= 9.5 * Inside.y * (1 - 0.95 * day) * (1 + 0.5 * Clouds.y);
  // close to a fire it must not become a wall of light, and a faint yellow would look olive
  float all_ = dot(sum, kLight);
  sum *= lerp(1, float3(0.88, 0.80, 0.70), saturate((sum.r - sum.b * 2) / max(sum.r, 0.0001))) / (1 + 5.0 * all_);
  return float4(sum + beams, saturate(heat));
}

// How bright the picture is: the mean of the logarithm, as the eye does it. The sky counts less, the middle more. Pixel.z: how much of the
// new value is taken in this picture
float4 PS_Meter(float2 t : TEXCOORD0) : COLOR {
  float sum = 0, all = 0, low = 0, lows = 0.0001;
  for (int y = 0; y < 9; y++) for (int x = 0; x < 12; x++) {
    float2 q = float2((x + 0.5) / 12, (y + 0.5) / 9);
    float w = (1 - 0.6 * length(q - 0.5)) * (Sky(Raw(q)) ? 0.25 : 1);
    float l = dot(tex2Dlod(Picture, float4(q, 0, 0)).rgb, kLight), k = exp(-l * 18);
    sum += log(max(l, 0.01)) * w;
    all += w;
    low += l * k;
    lows += k;
  }
  // x: the mean, y: how dark the darkest parts are
  float2 now = float2(exp(sum / all), low / lows), before = tex2Dlod(Meter, float4(0.5, 0.5, 0, 0)).rg;
  return float4(before.x > 0.001 && before.x < 1 ? lerp(before, now, saturate(Pixel.z)) : now, 0, 1);
}

// Rays: the bright sky near the sun, with holes where something stands in front of it ...
float4 PS_RayStart(float2 t : TEXCOORD0) : COLOR {
  if (!Sky(Raw(t))) return 0;
  float away = length((t - SunPlace.xy) * float2(SunPlace.w, 1));
  float near = saturate(1 - away / 0.75);
  float light = dot(tex2D(Picture, t).rgb, kLight);
  return float4((near * near * near * (0.35 + light)).xxx, 1);
}
// ... pulled away from the sun. Twice: far, then the gaps between the steps
float4 PS_Ray(float2 t : TEXCOORD0) : COLOR {
  float2 way = (SunPlace.xy - t) * Pixel.z / 20;
  float n = Even(t / Pixel.xy);
  float sum = 0, all = 0, w = 1;
  for (int i = 0; i < 20; i++) {
    sum += tex2Dlod(Picture, float4(t + way * (i + n * Pixel.w), 0, 0)).r * w;
    all += w;
    w *= 0.955;
  }
  return float4((sum / all).xxx, 1);
}

float4 PS_Final(float2 t : TEXCOORD0) : COLOR {
  // hot air over fires bends the picture behind it
  float heat = tex2Dlod(Air, float4(t, 0, 0)).a * Inside.z;
  float2 hot = float2(t.x * SunPlace.w * 34, t.y * 34 + Above.w * 2.6);
  t += (float2(Noises(hot).x, Noises(hot + 31.7).x) - 0.5) * float2(1 / max(SunPlace.w, 0.1), 1) * 0.0045 * min(heat, 1);
  float3 c = tex2D(Picture, t).rgb;
  float4 soft = tex2D(Soft, t);

  // sharpness: never beyond the neighbours, so that edges get no bright seams
  float3 a = tex2D(Picture, t + float2(Pixel.x, 0)).rgb, b = tex2D(Picture, t - float2(Pixel.x, 0)).rgb;
  float3 d = tex2D(Picture, t + float2(0, Pixel.y)).rgb, e = tex2D(Picture, t - float2(0, Pixel.y)).rgb;
  float3 lo = min(c, min(min(a, b), min(d, e))), hi = max(c, max(max(a, b), max(d, e)));
  c = clamp(c + (c * 4 - a - b - d - e) * (Frame.y > 0 ? 0.16 : 0.11) * Amount.z, lo, hi);

  // the air around lamps and fires, and beams of the sun. Air that shines also hides a little of what is behind it
  float3 shine = tex2D(Air, t).rgb;
  c = Screen(Linear(c) * (1 - 0.5 * saturate(dot(shine, kLight))) + Linear(shine));

  // the eye gets used to the light: a dark day gets brighter, a room full of lamps darker, and the night stays a night. White stays white
  [branch] if (Inside.w > 0) {
    float2 meter = tex2Dlod(Meter, float4(0.5, 0.5, 0, 0)).rg;
    float mean = clamp(meter.x, 0.02, 0.9), dark = Night();
    // fog lies over everything like milk. The darkest parts of the picture are allowed to be dark
    float black = min(max(meter.y - 0.075, 0) * 0.75, 0.050) * lerp(1, 0.35, dark) * saturate(Inside.w) * Rain.w;
    c = max(c - black * saturate(1 - dot(c, kLight) * 1.6), 0);
    float want = lerp(0.155, lerp(lerp(0.32, 0.23, Dusk()), 0.14, dark), Rain.w), most = lerp(1.75, lerp(2.05, 1.35, dark), Rain.w);
    float exposure = lerp(1, clamp(pow(want * (1 - mean) / (mean * (1 - want)), 0.75), 0.62, most), saturate(Inside.w));
    float was = max(c.r, max(c.g, c.b)), is = was * exposure / (1 + was * (exposure - 1));
    c *= is / max(was, 0.0001);
    soft.rgb *= exposure / (1 + dot(soft.rgb, kLight) * (exposure - 1));
  }

  // moonlight: dark things gain most, lights stay, and some of the blue goes, so that colors can be told apart again
  if (Extra.x > 0) {
    float gain = 1 + 1.9 * Extra.x;
    c = c * gain / (1 + c * (gain - 1));
    c = lerp(c, dot(c, kLight) * float3(0.84, 1.0, 1.42), 0.22 * saturate(Extra.x));
  }

  // shadows: dark areas get lighter as a whole, bright ones stay. What counts is the surrounding, so contrast inside of them remains
  float light = dot(c, kLight), around = dot(soft.rgb, kLight);
  if (Extra.x > 0) around = around * (1 + 1.9 * Extra.x) / (1 + around * 1.9 * Extra.x);
  // the sky needs none of it, and next to dark things it would get a bright seam
  if (Sky(Raw(t))) around = light;
  around = max(around, 0.004);
  // near a strong edge the surrounding means little: half of it is something else. This keeps bright seams away from dark things
  around = lerp(around, max(light, 0.004), saturate(abs(light - around) * 3.5 - 0.15) * 0.8);
  float lifted = lerp(pow(around, 1 - 0.13 * Amount.x), around, smoothstep(0.0, 0.35, around));
  // almost black stays almost black: there is nothing to see but noise
  float gain = lerp(1, min(lifted / around, 1 + 0.6 * Amount.x), smoothstep(0.004, 0.035, around));

  // clarity: more difference between a thing and its surrounding
  float detail = light - around;
  float wanted = around * gain + detail * gain * (1 + 0.30 * Amount.y * saturate(1 - abs(detail) * 5));
  c *= clamp(wanted / max(light, 0.004), 0.5, 3.0);

  // colors: pale ones gain more than strong ones
  float grey = dot(c, kLight), strong = max(c.r, max(c.g, c.b)) - min(c.r, min(c.g, c.b));
  c = max(lerp(grey.xxx, c, 1 + 0.26 * Amount.w * (1 - saturate(strong * 1.3))), 0);

  // depth: a soft S curve that only works where there is daylight, warm lights and cool shadows
  float day = smoothstep(0.10, 0.45, around);
  c = lerp(c, saturate((c - 0.32) * 1.16 + 0.32), 0.5 * day * Amount.w * (1 - saturate(Extra.x)));
  float tone = dot(saturate(c), kLight);
  c *= lerp(float3(0.975, 0.995, 1.035), float3(1.030, 1.005, 0.955), smoothstep(0.15, 0.75, tone)) * 0.9 * Amount.w * day + (1 - 0.9 * Amount.w * day);

  // what is very bright keeps its drawing: above this it gets brighter more and more slowly, and pale things get back some color
  float top = max(c.r, max(c.g, c.b));
  if (top > 0.52 && !Sky(Raw(t))) {
    float held = 0.52 + (top - 0.52) / (1 + (top - 0.52) * 1.9);
    c *= held / top;
    c = lerp(dot(c, kLight), c, 1 + 0.22 * saturate((top - 0.52) * 2.5));
  }

  // At night the eye sees hardly any color, except by a fire
  float lum = dot(c, kLight);
  c = lerp(c, lum * float3(0.82, 0.95, 1.28), 0.38 * Night() * Rain.w * (1 - smoothstep(0.18, 0.45, lum)) * saturate(1 - (c.r - c.b) * 4));
  // the lamps of a room are not the only color in it
  float room = (1 - Rain.w) * saturate(Inside.w);
  float3 white = Linear(c) * lerp(1, float3(0.90, 1.0, 1.30), room);
  white *= dot(Linear(c), float3(0.2126, 0.7152, 0.0722)) / max(dot(white, float3(0.2126, 0.7152, 0.0722)), 0.00001);
  c = Screen(white);
  c = lerp(c, dot(c, kLight), 0.10 * room);

  // glow around light, brighter without burning out
  float3 glow = soft.rgb * soft.a * 0.38 * More.x;
  c = 1 - (1 - saturate(c)) * (1 - saturate(glow));

  // a talk: what is behind gets soft
  if (Weather.z > 0) {
    float z = Sky(Raw(t)) ? 100000 : Far(Raw(t)), much = saturate((z / Weather.z - 1.7) * 0.55);
    if (much > 0) {
      float3 sum = tex2D(Picture, t).rgb;
      float all = 1, turn = frac(Even(t / Pixel.xy) - Frame.x + 1) * 6.2831853;
      for (int i = 0; i < 20; i++) {
        float s, k;
        sincos(turn + i * 2.3999632, s, k);
        float2 q = t + float2(k, s) * Pixel.xy * sqrt((i + 0.5) / 20) * 9 * much;
        // the people in front do not run into the background
        float dq = tex2Dlod(Depth, float4(q, 0, 0)).r, w = Sky(dq) || Far(dq) > Weather.z * 1.7 ? 1 : 0;
        sum += tex2Dlod(Picture, float4(q, 0, 0)).rgb * w;
        all += w;
      }
      // only the difference: the colors have been worked on already
      float3 plain = tex2D(Picture, t).rgb;
      c = max(c * clamp((sum / all + 0.06) / (plain + 0.06), 0.4, 2.5), 0) * saturate(much * 3) + c * (1 - saturate(much * 3));
    }
  }

  // rays. Texture 3 belongs to them now
  // things that are near keep their dark side
  if (SunPlace.z > 0) c = 1 - (1 - saturate(c)) * (1 - saturate(SunColor.rgb * tex2D(Corner, t).r * SunPlace.z * (0.45 + 0.55 * saturate(Far(Raw(t)) / 2500))));

  // a little noise, less than one step of color, hides stripes in dark skies and fog
  float n = frac(52.9829189 * frac(dot(t / Pixel.xy + More.y * 5.588238, float2(0.06711056, 0.00583715))));
  // not below zero: some renderers keep such colors and stumble over them later
  return float4(max(c + (n - 0.5) / 255, 0), 1);
}
