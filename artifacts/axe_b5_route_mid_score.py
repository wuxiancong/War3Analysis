# Mid-river proximity score for sentinel 5-camp courier routes
import math

def mid_score(p):
    x, y = p
    d_diag = abs(x - y) / math.sqrt(2)  # dist to river diagonal y=x
    d_origin = math.hypot(x, y)
    return d_diag, d_origin

routes = {
    "F5_old_west_X": dict(P=(-304, -2704), E=(-656, -3344), X=(-1104, -3408)),
    "F5_kCC_east": dict(P=(464, -3664), E=(-144, -3440), X=(528, -3600)),
    "I5": dict(P=(1008, -4432), E=(1808, -4176), X=(2256, -3664)),
    "E5_sw": dict(P=(2544, -4240), E=(2944, -3952), X=(2240, -4480)),
    "E5_old_east": dict(P=(2544, -4240), E=(3376, -4048), X=(3824, -4368)),
    "B5": dict(P=(2224, -5584), E=(3280, -5136), X=(3856, -5456)),
    "W5_nw": dict(P=(-1200, -3792), E=(-1320, -4510), X=(-2064, -4464)),
}

# Mid lane corridor for radiant: roughly points near (-500..1500, -1500..500) mid fight zone
def near_mid(p, dd, do):
    x, y = p
    # West of F5 toward mid tower / river: x < -700 and y > -3800
    if x < -700 and y > -3800:
        return "NEAR_MID_LANE"
    if dd < 900 and do < 2600:
        return "NEAR_RIVER"
    return "SAFE"

print("route.point coords diag_to_y=x origin_dist flag")
for name, r in routes.items():
    for k, p in r.items():
        dd, do = mid_score(p)
        print(f"{name}.{k} {p[0]},{p[1]} diag={dd:.0f} origin={do:.0f} {near_mid(p, dd, do)}")
