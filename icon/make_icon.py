# GivEnergyArchiver's icon: a battery holding a day's bars. Run with a Python that has numpy.
import os, sys
HERE = os.path.dirname(os.path.abspath(__file__))
sys.path.insert(0, os.environ.get('SYNTHLIB_DIR', os.path.join(HERE, '../../SynthLib')) + '/tools')
from iconDraw import *

tile()
paint(rounded(.5, .2, .16, .08, .02), (.80, .83, .86))
paint(rounded(.5, .53, .46, .60, .07), (.80, .83, .86))
paint(rounded(.5, .53, .40, .54, .045), (.12, .12, .14))
for i, v in enumerate((.12, .27, .42, .33, .18)):
    paint(rounded(.356 + .072 * i, .77 - v / 2, .05, v, .012), (.98, .78, .25) if v > .3 else (.36, .78, .47))
write(HERE + '/AppIcon-1024.png')
