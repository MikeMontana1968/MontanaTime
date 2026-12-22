"""
MontanaTime back case: a pocket-watch shell on a moulded base.

Two printed parts, glued together and located by two loose pins:
  Shell  prints with its back flat on the bed and the opening up. The back edge
         starts with a 45 degree chamfer so it needs no support.
  Base   prints standing on its desk face.

Run inside FreeCAD (Macro > Execute, or exec() from the Python console).
It rebuilds the document "MontanaTimeCase" from the numbers below, so change
a number and run it again.

Frames
  Shell frame: the display disc lies in the XY plane, its glass at z = 0 and
  the electronics behind it toward +z. +y is the top of the clock as it will
  stand, +x is the viewer's LEFT when looking at the glass
  (and the right when looking at the back, as in Waveshare's board drawing).
  World frame: the desk is z = 0, the glass faces +Y, and the clock leans back.

The board is mounted with its USB-C edge DOWN, which is upside down from
Waveshare's drawing (the firmware rotates the picture). Board positions are
taken from Waveshare's dimension drawing; values marked ESTIMATE were read off
the picture and must be measured on a real board before printing.
"""
import math

import FreeCAD as App
import Part
from FreeCAD import Vector as V

# ---------- numbers to play with (mm) ----------
LEAN_DEG = 15.0          # lean back from vertical

DISC_D = 115.0           # display disc
DISC_T = 6.0
FIT = 0.2                # gap around the disc
WALL = 2.0               # shell wall around the disc
LIP = 0.6                # how far the snap lip overhangs the glass edge
LIP_T = 1.2
DEPTH = 18.5             # inside depth behind the glass (board stack is 15)
BACK_T = 2.5             # back wall
DOME_R = 12.0            # rounding of the back edge

BOARD_W, BOARD_H = 85.5, 65.0
BOARD_UP = 4.8           # ESTIMATE: board centre above disc centre (as mounted)

# The base is a second "dial back" lying on the desk: an oval puck with the
# same rounded edge, as wide as the shell, which the shell sinks into.
BASE_H = 24.0            # base thickness
BASE_UNDER = 14.0        # desk to the lowest point of the shell (rest is sunk in)
BASE_RY = 45.0           # front-to-back half-size (side-to-side matches the shell)
BASE_BACK = -22.0        # centre of the oval, behind the glass plane

CABLE_X0, CABLE_X1 = -36.0, -3.0  # channel under the two USB-C sockets
CABLE_Z0, CABLE_Z1 = 7.0, 17.0
# Weights: pieces of 1 in x 1/4 in steel flat bar cut 2 in long, stacked and glued in.
WEIGHT = (50.8, 25.4, 6.35)      # length (side to side), width, thickness of one piece
WEIGHT_N = 3                     # how many are stacked
WEIGHT_FIT = 0.6                 # extra room in the pocket
WEIGHT_X, WEIGHT_Y = -2.0, -11.0 # pocket corner nearest the cable tunnel and the dial

EXIT_H = 12.0            # cable exit at the back of the base

USBA_W, USBA_Y = 22.0, -0.7      # keyboard port opening (ESTIMATE for height)
PIN_D, PIN_L = 4.0, 10.0         # loose alignment pins between shell and base
PIN_FIT = 0.2                    # extra on the pin hole diameter
PIN_X = (30.0, 6.0)              # both clear of the cable channel
SCREW_D = 3.4            # M3 clearance; thread size is NOT confirmed
# ESTIMATE: the four board screws, 58 x 49 mm apart
SCREWS = [(-39.25, -24.2), (18.75, -24.2), (-39.25, 24.8), (18.75, 24.8)]

# ---------- derived ----------
R_POCKET = DISC_D / 2 + FIT
R_OUT = R_POCKET + WALL
R_IN = R_OUT - BACK_T
Z_BACK = DEPTH + BACK_T
Z_FRONT = -LIP_T


def cyl(r, z0, z1, x=0.0, y=0.0):
    return Part.makeCylinder(r, z1 - z0, V(x, y, z0))


def box(x0, x1, y0, y1, z0, z1):
    return Part.makeBox(x1 - x0, y1 - y0, z1 - z0, V(x0, y0, z0))


def round_back(solid, radius, z):
    """Fillet the circular edge of a cylinder that lies at height z."""
    edges = [e for e in solid.Edges
             if abs(e.BoundBox.ZMin - z) < 1e-6 and abs(e.BoundBox.ZMax - z) < 1e-6]
    return solid.makeFillet(radius, edges)


# ---------- shell, in its own frame ----------
outer = round_back(cyl(R_OUT, Z_FRONT, Z_BACK), DOME_R, Z_BACK)
# The shell prints back-down. A fillet leaves the bed almost flat, which sags,
# so fill under it with a 45 degree cone that meets the fillet at its 45 degree point.
_k = DOME_R * (1 - math.sqrt(0.5))
outer = outer.fuse(Part.makeCone(R_OUT - _k, R_OUT - 2 * _k, _k, V(0, 0, Z_BACK - _k)))

inner = round_back(cyl(R_IN, DISC_T, DEPTH), DOME_R - BACK_T, DEPTH)
hollow = inner.fuse(cyl(R_POCKET, 0, DISC_T + 0.2))
hollow = hollow.fuse(cyl(DISC_D / 2 - LIP, -200, 0.01))       # way in for the disc

cuts = [
    # cable channel: from the USB-C sockets straight down into the base
    # (it stops just below the shell; the exit tunnel in the base takes over)
    box(CABLE_X0, CABLE_X1, -(R_OUT + 7), -28, CABLE_Z0, CABLE_Z1),
    # keyboard port (USB-A), on the viewer's left
    box(BOARD_W / 2 - 2, R_OUT + 5, USBA_Y - USBA_W / 2, USBA_Y + USBA_W / 2, 7, DEPTH),
]
cuts += [cyl(SCREW_D / 2, 8, Z_BACK + 5, x, y) for x, y in SCREWS]
cuts += [box(-10, 14, y, y + 1.6, DEPTH - 2, Z_BACK + 5) for y in (30, 34, 38, 42)]   # vents

# ---------- into the world: stand up, lean back, lift ----------
lean = App.Rotation(V(1, 0, 0), 90 + LEAN_DEG)
a = math.radians(90 + LEAN_DEG)
# lowest point of the shell is on its bottom edge at the back of the dome start
drop = max(R_OUT * math.sin(a) - z * math.cos(a) for z in (Z_FRONT, Z_BACK - DOME_R))
lift = App.Placement(V(0, 0, drop + BASE_UNDER), lean)


def place(shape):
    s = shape.copy()
    s.Placement = lift
    return s


# ---------- base, in the world ----------
puck = round_back(cyl(R_OUT, 0, BASE_H), DOME_R, BASE_H)
squash = App.Matrix()
squash.A22 = BASE_RY / R_OUT
base = puck.transformGeometry(squash)
base.translate(V(0, BASE_BACK, 0))
# nothing in front of the glass: slice the base off along the bezel plane
base = base.cut(place(box(-200, 200, -200, 200, -400, Z_FRONT)))

channel = cuts[0]
shell = place(outer)
for c in [hollow] + cuts:
    shell = shell.cut(place(c))

base = base.cut(place(outer))            # saddle that the shell sits in
base = base.cut(place(channel))
# cable exit: an open-bottomed tunnel out of the back of the base
base = base.cut(box(CABLE_X0 + 1, CABLE_X1 - 2, -100, 11, -1, EXIT_H))
# pocket underneath for the weights, open to the desk
wl, ww, wt = WEIGHT
pocket = box(WEIGHT_X, WEIGHT_X + wl + WEIGHT_FIT, WEIGHT_Y - ww - WEIGHT_FIT, WEIGHT_Y,
             -1, wt * WEIGHT_N + WEIGHT_FIT)
base = base.cut(pocket)

# alignment pins: parallel holes through the shell wall and into the base
pins = []
for x in PIN_X:
    top = -math.sqrt(R_OUT ** 2 - x ** 2) + WALL + 1.0
    start, down = V(x, top, 10), V(0, -1, 0)
    hole = place(Part.makeCylinder((PIN_D + PIN_FIT) / 2, PIN_L + 0.5, start, down))
    shell = shell.cut(hole)
    base = base.cut(hole)
    pins.append(place(Part.makeCylinder(PIN_D / 2, PIN_L, start, down)))

shell = shell.removeSplitter()
base = base.removeSplitter()

# ---------- document ----------
NAME = "MontanaTimeCase"
doc = App.getDocument(NAME) if NAME in App.listDocuments() else App.newDocument(NAME)
for o in list(doc.Objects):
    doc.removeObject(o.Name)

parts = {}
for name, shape in (("Shell", shell), ("Base", base), ("Pins", Part.makeCompound(pins))):
    parts[name] = doc.addObject("Part::Feature", name)
    parts[name].Shape = shape

# stand-ins for the display, to judge the fit; not for printing
disc = doc.addObject("Part::Feature", "Display")
disc.Shape = place(cyl(DISC_D / 2, 0, DISC_T))
board = doc.addObject("Part::Feature", "Board")
board.Shape = place(box(-BOARD_W / 2, BOARD_W / 2, BOARD_UP - BOARD_H / 2,
                        BOARD_UP + BOARD_H / 2, 12.4, 14.0))
doc.recompute()

if App.GuiUp:
    parts["Shell"].ViewObject.ShapeColor = (0.80, 0.62, 0.30)
    parts["Base"].ViewObject.ShapeColor = (0.55, 0.40, 0.20)
    parts["Pins"].ViewObject.ShapeColor = (0.85, 0.85, 0.85)
    disc.ViewObject.ShapeColor = (0.05, 0.05, 0.06)
    board.ViewObject.ShapeColor = (0.10, 0.25, 0.60)

print("pocket touches shell: %.2f mm3, roof over pocket: %.1f mm" % (
    pocket.common(shell).Volume, BASE_H - (wt * WEIGHT_N + WEIGHT_FIT)))
for name in ("Shell", "Base"):
    sh = parts[name].Shape
    bb = sh.optimalBoundingBox(False, False)
    print("%-5s valid %s  solids %d  %.1f x %.1f x %.1f mm  %.1f cm3" % (
        name, sh.isValid(), len(sh.Solids), bb.XLength, bb.YLength, bb.ZLength, sh.Volume / 1000.0))
