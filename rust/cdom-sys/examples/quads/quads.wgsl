struct View { size: vec2f, pad: vec2f };
@group(0) @binding(0) var<uniform> view: View;
struct Out {
    @builtin(position) pos: vec4f,
    @location(0) local: vec2f,
    @location(1) half: vec2f,
    @location(2) colour: vec4f,
    @location(3) radius: f32,
};
@vertex fn vs(@builtin(vertex_index) v: u32, @location(0) rect: vec4f, @location(1) colour: vec4f,
        @location(2) radius: f32) -> Out {
    var corners = array<vec2f, 6>(vec2f(0, 0), vec2f(1, 0), vec2f(0, 1), vec2f(0, 1), vec2f(1, 0), vec2f(1, 1));
    let c = corners[v];
    let half = rect.zw * 0.5;
    let local = (c * 2.0 - 1.0) * (half + 1.0);
    let p = rect.xy + half + local;
    var o: Out;
    o.pos = vec4f(p.x / view.size.x * 2.0 - 1.0, 1.0 - p.y / view.size.y * 2.0, 0.0, 1.0);
    o.local = local;
    o.half = half;
    o.colour = colour;
    o.radius = radius;
    return o;
}
@fragment fn fs(i: Out) -> @location(0) vec4f {
    let q = abs(i.local) - i.half + i.radius;
    let d = length(max(q, vec2f(0.0))) + min(max(q.x, q.y), 0.0) - i.radius;
    let aa = max(fwidth(d), 0.0001);
    let cover = clamp(0.5 - d / aa, 0.0, 1.0) * i.colour.a;
    return vec4f(i.colour.rgb * cover, cover);
}
