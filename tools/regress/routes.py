"""The scripted runs of tools/regress/regress.py. COLO_INPUT counts pad reads (host/test.c); the deterministic
clock makes a route exact, so a press that lands on one frame lands there every time. A change to what the
game does before a press can move what it lands on: the run then fails, and the route may need redoing.
Buttons as in host/test.c: 0100 A, 0008 Up, 0004 Down, 0002 Right, 0001 Left; FROM-TO:0000:X:Y holds the stick."""


def presses(start, stop, step, buttons='0100'):
    return ['%d:%s' % (n, buttons) for n in range(start, stop + 1, step)]


# the title, the memory card's "no save file", create one, and the mode menu
TITLE = ['2300:0100', '2900:0100', '3300:0100', '3700:0100']

# Battle Mode: Battle Now, single battle, Normal, the preset teams, then a move each turn
BATTLE_NOW = TITLE + ['3900:0002', '4000:0100', '4250:0100', '4500:0100', '4750:0100', '5250:0100', '5750:0008',
                      '5900:0001', '6050:0002', '6200:0004', '6400:0008', '6500:0100'] + presses(6850, 9000, 400)

# Story Mode: new game, YES, the name screen, the opening movie (skipped by A), Outskirt Stand
STORY = TITLE + ['4400:0100', '4700:0008', '4850:0100'] + presses(5000, 6000, 120) + ['6100:0008', '6200:0100', '6400:0100', '6600:0100']
# up to the ramp, the jeep's cutscene, into the stand, the news, back out: Rider Willie stops Wes
WILLIE = STORY + ['7300-7700:0000:-70:90', '7900-8300:0000:-90:0'] + presses(8300, 9400, 100) + \
    ['9600-9740:0000:0:-100', '9760-9784:0000:-100:0', '9800-10300:0000:0:100'] + presses(10400, 10950, 90) + \
    ['11100-11150:0000:100:-40', '11200:0100', '11300:0100', '11400-11430:0000:100:0', '11480:0100', '11580:0100',
     '11680:0100', '11780:0100', '11900:0100', '12100:0100', '12300:0100', '12500:0100', '12700:0100']
# turn 1: Taunt and Reflect, so that a Zigzagoon's Tackle hurts Umbreon; turn 2: ITEMS, Super Potion, USE, Umbreon.
# It heals 3 of 88: the bag fix of 2d75143, which said "It's meaningless to use that item" before
ITEM = WILLIE + ['14200:0100', '14300:0004', '14420:0100', '14560:0100', '14700:0100', '14820:0004', '14940:0100'] + \
    presses(15300, 16500, 200) + ['16900:0002', '17040:0100', '17200:0100', '17360:0100', '17520:0100']

RUNS = {
    'boot': dict(desc='the logos, through the real movies, to the title', state=[300, 600, 900, 1500, 2500], exit_at=2600,
                 log=['movie: movie/tpc.thp', 'movie: movie/gs_logo.thp'], frames=(100, 2600, 100)),
    'attract': dict(desc='left at the title: the attract movie and its battle scene', state=[5000, 7000, 8000, 8900], exit_at=9000,
                    log=['movie: movie/autodemo01.thp'], frames=(5000, 9000, 60)),
    'battle-now': dict(desc='a new save, Battle Now, the stadium, a battle to its first faint', env={'COLO_INPUT': ','.join(BATTLE_NOW)},
                       state=[3600, 5000, 7000, 8400, 9000, 9500], exit_at=9600, frames=(4000, 9500, 60)),
    'story-item': dict(desc='a new story to Rider Willie, taking a hit and using a Super Potion in battle', env={'COLO_INPUT': ','.join(ITEM)},
                       state=[5000, 7000, 9500, 11000, 14000, 16800, 17400, 17800], exit_at=17900,
                       log=['movie: movie/openingdemo.thp'], frames=(7000, 17800, 90)),
    'story-hd': dict(desc='story-item with the HD models the game starts with: a cutscene, a building, talking and a battle',
                     env={'COLO_INPUT': ','.join(ITEM), 'COLO_HD_MODELS': '1'}, state=[7000, 9500, 11000, 14000, 16800, 17400, 17800],
                     exit_at=17900, log=['hd models: field_common.fsys: 2 of 7'], frames=(7000, 17800, 90)),
}
for spec in RUNS.values():
    spec.setdefault('env', {})['COLO_INPUT_HOLD'] = '8'
# a New Game as retail's: no hero picker before the name, no starter question after it (the routes predate both)
for name in ('story-item', 'story-hd'):
    RUNS[name]['env'].update({'COLO_CHOOSE_HERO': '0', 'COLO_CHOOSE_STARTERS': '0'})

GROUPS = {'quick': list(RUNS), 'all': list(RUNS)}
