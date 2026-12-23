"""Which game this checkout builds (COLO_GAME: colosseum, the default, or xd) and what differs between them
for the build tools: the decomp, its version id, the names of the patch files and of the executable."""
import os

NAME = os.environ.get('COLO_GAME') or 'colosseum'
if NAME == 'xd':
    ID = 'GXXE01'                 # the decomp's version (config/<ID>, build/<ID>, orig/<ID>)
    DECOMP_DIR = 'pkmn-xd'        # the decomp's folder beside this checkout, when DECOMP is not set
    PATCHES = 'pkmn-xd'           # patches/<PATCHES>-base.txt, -port.patch, -port.json, and patches/<SERIES>
    SERIES = 'series-xd'
    EXE = 'xd'
elif NAME == 'colosseum':
    ID = 'GC6E01'
    DECOMP_DIR = 'pkmn-colosseum'
    PATCHES = 'pkmn-colosseum'
    SERIES = 'series'
    EXE = 'colosseum'
else:
    raise SystemExit('COLO_GAME is %r: colosseum or xd' % NAME)
XD = NAME == 'xd'

# host/ files that are Colosseum's features (they hook Colosseum's functions and addresses), left out of XD's
# executable until each has an XD version; XD's own host files are in host/xd/. gen4.c, mechanics.c, evolutions.c, hdtext.c,
# hdfont.c, battlespeed.c, quickmoves.c, movecategory.c, shiny.c, starters.c, randomizer.c, partner.c, gba.c and gba_virtual.c
# are shared: XD has a part of them (COLO_XD; the GBA link's XD hooks are host/xd/gbalink.c), and so is language.c
COLOSSEUM_ONLY = ('autosavegame.c', 'battlelog.c', 'menumodelbound.c', 'cameraanime.c', 'celebigift.c', 'cheathooks.c', 'coop.c', 'ecard.c', 'gbatrade.c',
                  'gsthread.c', 'hdmodels.c', 'labalarm.c',
                  'mtbattle.c', 'online.c', 'packcries.c', 'pcboxes.c', 'player.c', 'pokemonpacks.c', 'presence.c', 'purifyall.c',
                  'rel.c', 'saveanywhere.c', 'shadowtrade.c', 'test.c')

_P = (os.environ.get('COLO_PORT') or os.path.dirname(os.path.dirname(os.path.abspath(__file__)))).replace(os.sep, '/')
# build/ holds what both games share (the renderer, the GBA core, downloaded tools) and each game's executable;
# Colosseum's own build files are in build/ itself, as they always were, and XD's in build/xd-game
SHARED = _P + '/build'
B = SHARED + '/xd-game' if XD else SHARED
