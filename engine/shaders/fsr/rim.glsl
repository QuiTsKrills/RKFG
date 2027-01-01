// SPDX-License-Identifier: GPL-3.0-or-later. RKFG: what comes in or goes out at the rim is in one picture only, and no search can tell
// how it moves. Further in from there: the motion of the nearest place that is seen in both pictures, and is the same a little further.
// Of the three nearest of such ways the middle one, and for all of a strip the same, so that it stays in one piece.
// p: in blocks of 8 by 8; size: of the picture the flow belongs to
vec2 further_in(sampler2D flow, sampler2D luma, vec2 p, vec2 size, float stride, vec2 otherwise)
{
    const vec2 whole_ = vec2(textureSize(flow, 0)), middle = whole_ * 0.5, rim = min(p, whole_ - p);
    const vec2 far = texelFetch(flow, ivec2(p + clamp(middle - p, vec2(-8.0 * stride), vec2(8.0 * stride))), 0).xy;
    // straight in from the rim it comes over, in a corner it may be both; and a sign that stands still tells nothing of what moves behind it
    const bvec2 over = lessThan(rim * 8.0, abs(far) + 16.0);
    const vec2 way = any(over) ? vec2(over) : rim.x < rim.y ? vec2(1.0, 0.0) : vec2(0.0, 1.0);
    const bool moving = dot(abs(far), vec2(1.0)) > 3.0;
    const int ways = any(over) ? 9 : 1;
    // all of a strip looks at the same places, whatever its own depth
    const vec2 start = mix(p, mix(vec2(0.5), whole_ - 0.5, greaterThan(p, middle)), over);
    vec2 found_[3] = vec2[3](otherwise, otherwise, otherwise), plain[3] = found_;
    int n = 0, plain_n = 0;
    [[dont_unroll]] for (int i = 0; i < ways && n < 3; ++i)
    {
        const vec2 from = clamp(start + vec2(way.y, -way.x) * float((i & 1) == 0 ? i / 2 : -(i + 1) / 2) * stride, vec2(0.0), whole_ - 1.0);
        vec2 before = vec2(1e9);
        bool had_one = false;
        [[dont_unroll]] for (int k = 0; k < 9; ++k)
        {
            const vec2 q = from + way * clamp(middle - from, vec2(-stride * float(k)), vec2(stride * float(k)));
            const vec2 f = texelFetch(flow, ivec2(q), 0).xy, to = q * 8.0 + f, d = abs(f - before);
            const bool seen = !(moving && dot(abs(f), vec2(1.0)) < 1.0) && min(to.x, to.y) > 4.0 && max(to.x - size.x, to.y - size.y) < -4.0;
            if (seen && max(d.x, d.y) < 3.0)
            {
                if (ways == 1) return f;
                // what has no lines, like the sky, is asked only if there is nothing else
                const vec4 a = textureGather(luma, (q * 8.0 - 2.5) / size), b = textureGather(luma, (q * 8.0 + 2.5) / size), c = textureGather(luma, (q * 8.0 + vec2(2.5, -2.5)) / size);
                const vec4 high = max(a, max(b, c)), low = min(a, min(b, c));
                if (max(max(high.x, high.y), max(high.z, high.w)) - min(min(low.x, low.y), min(low.z, low.w)) >= 0.02) { found_[n++] = f; break; }
                if (!had_one) { if (plain_n < 3) plain[plain_n++] = f; had_one = true; }
            }
            before = seen ? f : vec2(1e9);
        }
    }
    if (n == 0) { if (plain_n == 0) return otherwise; found_ = plain; n = plain_n; }
    // the one that is nearest to all the others
    vec2 best = found_[0];
    float least = 1e9;
    for (int i = 0; i < n; ++i)
    {
        float sum = 0.0;
        for (int j = 0; j < n; ++j) sum += min(dot(abs(found_[i] - found_[j]), vec2(1.0)), 32.0);
        if (sum < least) { least = sum; best = found_[i]; }
    }
    return best;
}
