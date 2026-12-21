#!/usr/bin/env python3
"""A stand-in for the launcher and the room, for trying two games on one machine (docs/DEVELOPMENT.md).

usage: tools/online_relay.py PORT [LEVEL [SIZE]]

The first game to connect hosts and the second joins, and they go straight to the battle. START in the environment
replaces the start line, and RULES is a rules line sent before each config ('rules pick=1' with a SIZE of 3 has the
players pick three of their six on the game's screen). MEMBERS names a file of member lines (the launcher's Story
party: each Pokemon in full), sent to both games before the start line; a battle between Colosseum and XD needs them,
as the two games make a Pokemon from the seed differently. LOOKS names a file of look lines (who each player battles as,
and a battle model in their colours), sent the same way.

Any game that connects after those two is a spectator's: it gets `config 2`, the start, and both players' lines as
`from SIDE LINE`, every one so far and then each as it comes, as the launcher passes a room's to a spectator's game."""
import os, socket, sys, threading

port = int(sys.argv[1])
level, size = (sys.argv[2:4] + ['50', '6'][len(sys.argv[2:4]):])
start = os.environ.get('START', 'start 12345 HOST GUEST 6 9 3 25 150 130 143 94 149 65 248 59') + '\n'
rules = os.environ['RULES'] + '\n' if os.environ.get('RULES') else ''
members = ''.join(l.strip() + '\n' for l in open(os.environ['MEMBERS']) if l.startswith('member ')) if os.environ.get('MEMBERS') else ''
members += ''.join(l.strip() + '\n' for l in open(os.environ['LOOKS']) if l.startswith('look ')) if os.environ.get('LOOKS') else ''

server = socket.socket()
server.setsockopt(socket.SOL_SOCKET, socket.SO_REUSEADDR, 1)
server.bind(('127.0.0.1', port))
server.listen(4)
games = []
for side in range(2):
    game, _ = server.accept()
    game.setsockopt(socket.IPPROTO_TCP, socket.TCP_NODELAY, 1)
    games.append(game)
    print('connected', side, flush=True)
# each game's config once both are here, so that the host doesn't take itself to be waiting for a challenger
for side, game in enumerate(games):
    game.sendall((rules + f'config {side} {level} {size} 0\n').encode())
for game in games:
    game.sendall((members + start).encode())

lock = threading.Lock()
history, spectators = [], []   # every player line as a spectator's game has it, and those games


def spectate():
    while True:
        game, _ = server.accept()
        game.setsockopt(socket.IPPROTO_TCP, socket.TCP_NODELAY, 1)
        with lock:
            game.sendall((rules + f'config 2 {level} {size} 0\n' + members + start + ''.join(history)).encode())
            spectators.append(game)
        print('spectator connected,', len(history), 'lines so far', flush=True)


def pump(side):
    try:
        for line in games[side].makefile('r'):
            line = line.strip()
            print(side, line, flush=True)
            if line.startswith(('act ', 'irekae ', 'pick ')):
                games[1 - side].sendall((line + '\n').encode())
                with lock:
                    history.append(f'from {side} {line}\n')
                    for game in spectators:
                        try:
                            game.sendall(history[-1].encode())
                        except OSError:
                            pass
    except OSError:
        pass
    print(side, 'gone', flush=True)
    try:
        games[1 - side].sendall(b'left\n')
    except OSError:
        pass


threading.Thread(target=spectate, daemon=True).start()
threads = [threading.Thread(target=pump, args=(side,), daemon=True) for side in range(2)]
for thread in threads:
    thread.start()
for thread in threads:
    thread.join()
