#!/usr/bin/env python3
"""Hand fixes on top of the mechanical ones (prep.py, fixconf.py), applied to the mirror.
Each keeps the code's meaning; the reason is next to it."""
import os, re, sys
P = (os.environ.get('COLO_PORT') or os.path.dirname(os.path.dirname(os.path.abspath(__file__)))).replace(os.sep, '/')
M = os.environ.get('COLO_MIRROR', P + '/build/mirror')

def edit(rel, fn):
    p = os.path.join(M, rel)
    s = open(p, encoding='utf-8', errors='surrogateescape').read()
    t = fn(s)
    if t != s: open(p, 'w', encoding='utf-8', errors='surrogateescape').write(t); print('fixed', rel)

# CodeWarrior's cast-as-lvalue `(T*)p += n;` is `p = (void*)((T*)p + n);`
# Not `*(T*)p += n;`: that adds to what p points at, and is already C.
LV = re.compile(r'(?<!\*)\((\w+\s*\*+)\)\s*(\w+)\s*\+=\s*([^;]+);')
for root, dirs, files in os.walk(os.path.join(M, 'src')):
    for f in files:
        if f.endswith('.c'):
            rel = os.path.relpath(os.path.join(root, f), M)
            edit(rel, lambda s: LV.sub(lambda m: '%s = (void*)((%s)%s + (%s));' % (m.group(2), m.group(1), m.group(2), m.group(3)), s))

# A unit MWCC built as C++ only for its .bss order: the extern "C" wrapper is not C.
edit('src/game/menuPokemonChange_r51_8002DF10_suffix.c', lambda s: s.replace('extern "C" {\n#include "src/game/menuPokemonChange.c"\n}', '#include "src/game/menuPokemonChange.c"'))

# fightTargetGetPtrAsNowFightType returns the target's pointer (its callers use it as one).
for root, dirs, files in os.walk(M):
    for f in files:
        if f.endswith(('.c', '.h')):
            rel = os.path.relpath(os.path.join(root, f), M)
            edit(rel, lambda s: re.sub(r'\bvoid(\s+)(fightTargetGetPtrAsNowFightType\s*\()', r'void*\1\2', s))

# The GS math wrappers were matched as calls that pass the caller's registers straight
# through (PowerPC tail calls); in C the arguments and results have to be passed.
for root, dirs, files in os.walk(os.path.join(M, 'src')):
    for f in files:
        if f.endswith('.c'):
            rel = os.path.relpath(os.path.join(root, f), M)
            edit(rel, lambda s: s.replace('extern void GSmtx44Perspective(u8*);', 'extern void GSmtx44Perspective(u8*, f32, f32, f32, f32);'))
edit('src/game/gs_math_mtx44.c', lambda s: s.replace('void GSmtx44Perspective(u8* p)\n{\n    C_MTXPerspective();\n}',
     'void GSmtx44Perspective(u8* p, f32 fovy, f32 aspect, f32 n, f32 f)\n{\n    ((void (*)(void*, f32, f32, f32, f32))C_MTXPerspective)(p, fovy, aspect, n, f);\n}')
     .replace('void GSmtx44Ortho(void* p, f32 a, f32 b, f32 c, f32 d, f32 e, f32 f) { C_MTXOrtho(); }',
              'void GSmtx44Ortho(void* p, f32 a, f32 b, f32 c, f32 d, f32 e, f32 f) { ((void (*)(void*, f32, f32, f32, f32, f32, f32))C_MTXOrtho)(p, a, b, c, d, e, f); }'))
edit('src/game/gs_gfx_range_800D9AF0.c', lambda s: s.replace('u8 tmp[0x48]; GSmtx44Perspective(tmp); GXSetProjection(tmp, 0);',
     'u8 tmp[0x48]; GSmtx44Perspective(tmp, a, b, c, d); GXSetProjection(tmp, 0);'))
edit('src/game/gs_math_vec.c', lambda s: s.replace('void GSvecDot(void) { PSVECDotProduct(); }', 'f32 GSvecDot(void* a, void* b) { return ((f32 (*)(void*, void*))PSVECDotProduct)(a, b); }')
     .replace('void GSvecSquareDistance(void) { PSVECSquareDistance(); }', 'f32 GSvecSquareDistance(void* a, void* b) { return ((f32 (*)(void*, void*))PSVECSquareDistance)(a, b); }')
     .replace('void GSvecDistance(void) { PSVECDistance(); }', 'f32 GSvecDistance(void* a, void* b) { return ((f32 (*)(void*, void*))PSVECDistance)(a, b); }')
     .replace('void vecMag(void) { PSVECMag(); }', 'f32 vecMag(void* a) { return ((f32 (*)(void*))PSVECMag)(a); }'))

# fadeEffectHookFunction_carde is a fade hook (FadeHook: pending, four times, the texture)
# matched as a tail call to fn_801C5F6C passing the registers through unchanged.
edit('src/game/effect/fade_effect.c', lambda s: s.replace(
     'f32 fadeEffectHookFunction_carde(void) {\n    extern f32 fn_801C5F6C__c77(void);\n    return fn_801C5F6C__c77();\n}',
     'u8 fadeEffectHookFunction_carde(u8 pending, f32 elapsed, f32 duration, f32 hookElapsed, f32 hookDuration, void* texture) {\n'
     '    extern u32 fn_801C5F6C__c77(u32, void*, f32, f32, f32, f32);\n'
     '    return fn_801C5F6C__c77(pending, texture, elapsed, duration, hookElapsed, hookDuration);\n}')
     .replace('extern f32 fadeEffectHookFunction_carde(void);', 'extern u8 fadeEffectHookFunction_carde(u8, f32, f32, f32, f32, void*);'))
edit('include/game/battle/battle.h', lambda s: s.replace('f32  fadeEffectHookFunction_carde(void);',
     'u8 fadeEffectHookFunction_carde(u8, f32, f32, f32, f32, void*);'))

# gfxSetPerspective/gfxSetOrtho record all four parameters (retail passes them in f1-f4 through the variadic call).
edit('src/game/gs_gfx_range_800D9AF0.c', lambda s: s.replace('gfxRecordCommand(0x3a, 0xe, a); }', 'gfxRecordCommand(0x3a, 0xe, a, b, c, d); }')
     .replace('gfxRecordCommand(0x39, 0xe, a); }', 'gfxRecordCommand(0x39, 0xe, a, b, c, d); }'))
# spriteSetEnv: retail loads f1 from @43 (lbl_8047CD64) right before bl tan.
edit('src/game/gs_thread.c', lambda s: s.replace('    t = (f32)tan();\n    z = y / t;', '    { extern f32 lbl_8047CD64; t = (f32)((double (*)(double))tan)((double)lbl_8047CD64); }\n    z = y / t;'))

# Variadic functions written against MSL's PowerPC va_list (__builtin_va_info/__va_arg):
# use the host compiler's variadic arguments instead.
def host_varargs(s):
    if '__va_arg' not in s and '__builtin_va_info' not in s: return s
    s = re.sub(r'\*\s*\(\s*((?:const\s+)?[A-Za-z_]\w*(?:\s*\*)*)\s*\*\s*\)\s*__va_arg\s*\(\s*(\*?\s*\w+)\s*,\s*\d+\s*\)', r'__builtin_va_arg(\2, \1)', s)
    s = re.sub(r'\*\s*__va_arg\s*\(\s*(\*?\s*\w+)\s*,\s*\d+\s*\)', r'__builtin_va_arg(\1, u32)', s)
    s = re.sub(r'\\\n\s*\(\s*\(void\)', '((void)', s)
    def stmt(m):
        before = s[:m.start()]
        k = before.rfind('...)')
        params = before[before.rfind('(', 0, k) + 1:k]
        last = re.findall(r'(\w+)\s*,\s*$', params)
        return '__builtin_va_start(%s, %s);' % (m.group(1), last[0]) if last else m.group(0)
    s = re.sub(r'__builtin_va_info\s*\(\s*&\s*(\w+)\s*\)\s*;', stmt, s)
    # The shop's text formatters fill their va_list in by hand with PowerPC's frame layout. On
    # the host that reads the saved frame pointer as the first argument: a price shown as a
    # stack address, and item names and counts lost.
    s = re.sub(r'\*\s*\(\s*u32\s*\*\s*\)\s*(\w+)\s*=\s*0x0\d000000\s*;\s*\1\[0\]\.overflow_arg_area\s*=[^;]*;\s*\1\[0\]\.reg_save_area\s*=[^;]*;', stmt, s)
    s = re.sub(r'#define\s+(\w+)\(\s*(\w+)\s*,\s*(\w+)\s*\)\s*\(\s*\(void\)\s*\(?\s*\3\s*\)?\s*,\s*__builtin_va_info\s*\(\s*&\s*\(?\s*\2\s*\)?\s*\)\s*\)',
               r'#define \1(\2, \3) __builtin_va_start(\2, \3)', s)
    for ap in set(re.findall(r'__builtin_va_arg\(\s*\*?\s*(\w+)\s*,', s)) | set(re.findall(r'__builtin_va_start\(\s*(\w+)\s*,', s)):
        s = re.sub(r'^(\s*)(?!return\b)[A-Za-z_]\w*\s+' + ap + r'\s*;', r'\1__builtin_va_list ' + ap + ';', s, flags=re.M)
    return s
for root, dirs, files in os.walk(os.path.join(M, 'src')):
    for f in files:
        if f.endswith('.c') and '/crt' not in root and '/dolphin' not in root:
            edit(os.path.relpath(os.path.join(root, f), M), host_varargs)

# MSL's va_list typedefs repeated in game files: the host's
for root, dirs, files in os.walk(M):
    for f in files:
        if f.endswith(('.c', '.h')) and '/crt' not in root and '/dolphin' not in root:
            edit(os.path.relpath(os.path.join(root, f), M), lambda s: re.sub(r'typedef\s+\w+\s+(\w*[Vv]a_?[Ll]ist\w*)\s*\[\s*1\s*\]\s*;', r'typedef __builtin_va_list \1;', s))

# _modelBoundPObj hands its callbacks a ModelBoundArgs (model, matrix, matrices, flags):
# _modelBoundBeginSurface writes the flags at +0xC. The array needs that fourth slot (on the
# console the write landed in frame padding; on the host it smashed the saved registers).
for root, dirs, files in os.walk(os.path.join(M, 'src/game')):
    for f in files:
        if f.startswith('gs_model_bound') and f.endswith('.c'):
            edit(os.path.relpath(os.path.join(root, f), M), lambda s: s.replace('    void* args[3];\n\n    obj = (vertex_obj = pobj);', '    void* args[4];\n\n    obj = (vertex_obj = pobj);'))

# main.c's sound/save helpers call gamedatasaveBiosGetPtr() with no argument: retail passes
# r3 through, which still holds fn_80128E04()'s result from the condition just before.
# (the chain is savedataGetWorkPtr() -> fn_80128E04(ptr), an identity check -> gamedatasaveBiosGetPtr(ptr))
edit('src/game/main.c', lambda s: s.replace('        mixer = gamedatasaveBiosGetPtr();', '        mixer = ((void* (*)(void*))gamedatasaveBiosGetPtr)((void*)savedataGetWorkPtr());')
     .replace('        mixer = ((void* (*)(void*))gamedatasaveBiosGetPtr)((void*)fn_80128E04());', '        mixer = ((void* (*)(void*))gamedatasaveBiosGetPtr)((void*)savedataGetWorkPtr());')
     .replace('savedataGetWorkPtr() != 0 && fn_80128E04() != 0', 'savedataGetWorkPtr() != 0 && ((u32 (*)(void*))fn_80128E04)((void*)savedataGetWorkPtr()) != 0'))
edit('src/game/gs_range_801C766C.c', lambda s: s.replace('    savedataGetStatus(0, 1);\n    save = gamedatasaveBiosGetPtr();',
     '    save = ((void* (*)(void*))gamedatasaveBiosGetPtr)((void*)savedataGetStatus(0, 1));   /* r3 passes through */'))
# fn_80128E04(ptr) is an identity check every caller feeds savedataGetWorkPtr()'s result through r3.
for root, dirs, files in os.walk(os.path.join(M, 'src/game')):
    for f in files:
        if f.endswith('.c'):
            edit(os.path.relpath(os.path.join(root, f), M), lambda s: re.sub(r'\bfn_80128E04\(\)', '((void* (*)(void*))fn_80128E04)((void*)savedataGetWorkPtr())', s) if 'fn_80128E04()' in s else s)

# Field resource post-load callbacks pass their (resId, loadMode) to GSresGetResource through r3/r4
# (retail: no instruction touches r3/r4 before the call), and the result on to the next call.
edit('src/game/gs_field_resource.c', lambda s: s
     .replace('void* floorReadTexPostFunc(void) {\n    void* result = GSresGetResource();', 'void* floorReadTexPostFunc(u32 resId, u32 loadMode) {\n    void* result = GSresGetResource(resId, loadMode);')
     .replace('void* floorReadColPostFunc(void) {\n    void* result = GSresGetResource();\n    fn_8010CFE4();', 'void* floorReadColPostFunc(u32 resId, u32 loadMode) {\n    void* result = GSresGetResource(resId, loadMode);\n    ((s32 (*)(void*))fn_8010CFE4)(result);')
     .replace('    extern void* GSresGetResource(void);\n    extern void HSD_ArchiveParse', '    extern void HSD_ArchiveParse')
     .replace('    archive = GSresGetResource();\n    HSD_ArchiveParse', '    archive = ((void* (*)(u32, u32))GSresGetResource)(resId, loadMode);\n    HSD_ArchiveParse'))
# scriptExecTask: r3 still holds GSthreadGetCurrentThread()'s result from the condition.
edit('src/game/field_range_801CB180.c', lambda s: s.replace('        task = fn_800F036C();', '        task = ((s32 (*)(void*))fn_800F036C)(GSthreadGetCurrentThread());'))
# gfxGetCameraMatrix: r3 still holds GScameraGetActiveCamera()'s result from the check.
edit('src/game/gs_gfx_layer_state.c', lambda s: s
     .replace('case 0: return GScameraGetMatrixPtr();', 'case 0: return ((u32 (*)(void*))GScameraGetMatrixPtr)((void*)GScameraGetActiveCamera());')
     .replace('case 1: return GScameraGetInvMatrixPtr();', 'case 1: return ((u32 (*)(void*))GScameraGetInvMatrixPtr)((void*)GScameraGetActiveCamera());')
     .replace('case 2: return GScameraGetProjMatrixPtr();', 'case 2: return ((u32 (*)(void*))GScameraGetProjMatrixPtr)((void*)GScameraGetActiveCamera());'))

# Port feature: 60 fps. The retrace wait is the game's frame pacing (mode 1 = every other
# retrace); the game advances its logic by the measured frame step, so waiting one retrace
# (mode 0) runs it at 60 fps at the same speed. colo_frame_wait_mode() (host) picks it.
edit('src/game/main.c', lambda s: s.replace('    GSgfxWaitRetrace(lbl_80478DD0);', '    { extern u8 colo_frame_wait_mode(u8 mode); GSgfxWaitRetrace(colo_frame_wait_mode(lbl_80478DD0)); }'))

# Port feature: battle speed (host/battlespeed.c). The hooks say what is animating, once a frame:
# a sequence (every move, send-out and faint runs through wazaSequenceUpdate) or an HP or EXP bar;
# a sequence's sound effects stay quiet while it is skipped; and the battle script's waits, which are
# how long a message stays up, keep their length over a sequence.
edit('src/game/wazaSequence.c', lambda s: s.replace('    s32 pending = 0;\n\n    obj->state += elapsed;',
     '    s32 pending = 0;\n    extern void colo_battle_anim(u32 what);\n    colo_battle_anim(1);\n    obj->state += elapsed;'))
edit('src/game/wazaSequenceEntry.c', lambda s: s.replace('            started = soundStartRaw(node->resourceId, 0, 0);',
     '            { extern u8 colo_battle_sound_ok(void); started = colo_battle_sound_ok() ? soundStartRaw(node->resourceId, 0, 0) : 1; }'))
edit('src/game/menuFightStatus.c', lambda s: s.replace('        if (arg2 != 0) {\n            _threadSwitch();',
     '        if (arg2 != 0) {\n            { extern void colo_battle_anim(u32 what); colo_battle_anim(2); }\n            _threadSwitch();'))
edit('src/game/battle/battle_main.c', lambda s: s.replace('        while (elapsed < total) {\n            _threadSwitch();\n            elapsed += GSgetFrameStep();\n',
     '        while (elapsed < total) {\n            extern u32 colo_battle_wait_step(u32 step);\n            _threadSwitch();\n            elapsed += colo_battle_wait_step(GSgetFrameStep());\n'))
# Every battle message opens and closes here; a boosted one stays up long enough to read.
BATTLE_MSG = '    { extern u8 colo_battle_msg(u32 open); extern void _threadSwitch(void); while (colo_battle_msg(%d)) _threadSwitch(); }\n'
edit('src/game/win_msg_exact_80105A3C.c', lambda s: s
     .replace('void winMsgCloseFight(u32 wait)\n{\n    winMsgCloseMenu(wait);', 'void winMsgCloseFight(u32 wait)\n{\n' + BATTLE_MSG % 0 + '    winMsgCloseMenu(wait);')
     .replace('s32 winMsgOpenFightNoWait(u32 message, u32 wait, u8 pause)\n{\n    return', 's32 winMsgOpenFightNoWait(u32 message, u32 wait, u8 pause)\n{\n' + BATTLE_MSG % 1 + '    return')
     .replace('s32 winMsgOpenFight(u32 message, u32 wait, u8 pause)\n{\n    return', 's32 winMsgOpenFight(u32 message, u32 wait, u8 pause)\n{\n' + BATTLE_MSG % 1 + '    return'))

# menuCB_BattleStart.c: a block-scope declaration of the sprite table with its struct type,
# and a file-scope u8[] one later; give the block-scope one its own name (same symbol, link alias).
edit('src/game/menu/menuCB_BattleStart.c', lambda s: s
     .replace('    extern MenuCBBattleStartSpriteEntry lbl_802EF0A8[];', '    extern MenuCBBattleStartSpriteEntry lbl_802EF0A8__c9001[];')
     .replace('    MenuCBBattleStartSpriteEntry* entry = &lbl_802EF0A8[sprite->tableIndex];', '    MenuCBBattleStartSpriteEntry* entry = &lbl_802EF0A8__c9001[sprite->tableIndex];')
     .replace('// port: conflicting declaration // extern u8 lbl_802EF0A8[];', 'extern u8 lbl_802EF0A8[];'))

# Functions declared K&R `extern void f();` that return pointers (callers use the value).
edit('src/game/fight_range_exact_80222110.c', lambda s: s.replace('    extern void fn_801F025C();', '    extern void* fn_801F025C();'))
edit('src/game/menu/menu_carde_matrix.c', lambda s: s.replace('extern void windowSearchID();', 'extern void* windowSearchID();'))
# _sysvarsProcessData ignores both its parameters; retail does a bare bl.
edit('src/game/gs_range_80033278.c', lambda s: s.replace('= _sysvarsProcessData__FP16sysvarsFuncEntryPc();', '= ((s32 (*)(void*, void*))_sysvarsProcessData__FP16sysvarsFuncEntryPc)(0, 0);'))
# Undo aliases fixconf put on call statements it took for declarations: `extern f__cN(args with literals);`
for root, dirs, files in os.walk(os.path.join(M, 'src/game')):
    for f in files:
        if f.endswith('.c'):
            edit(os.path.relpath(os.path.join(root, f), M), lambda s: re.sub(r'^(\s*)extern (\w+__c\d+\([^;]*\b(?:0x[0-9A-Fa-f]+|\d+)\b[^;]*\));', r'\1\2;', s, flags=re.M) if '__c' in s else s)
edit('src/game/menu/menu_carde_matrix.c', lambda s: s.replace('extern void windowGetFreeWork();', 'extern void* windowGetFreeWork();'))
# ... and its one caller dereferences the result as the context pointer slot
edit('src/game/menu/menu_carde_matrix.c', lambda s: s.replace('context = *windowGetFreeWork(windowSearchID(0xA6));', 'context = *(MenuCardEMatrixContext**)windowGetFreeWork(windowSearchID(0xA6));'))
# CodeWarrior keeps a block-scope extern visible for the rest of the file; later functions
# here use these two floats without declaring them
def bs_floats(s):
    if 'COLO_BS_FLOATS' in s: return s
    i = [m.end() for m in re.finditer(r'^#include .*\n', s, flags=re.M)][0]   # the first: later ones can be conditional
    s = s[:i] + '/* COLO_BS_FLOATS */\nextern f32 lbl_8047BF60;\nextern f32 lbl_8047BF68;\n' + s[i:]
    # one type for every declaration of the two, so none of them conflicts
    return re.sub(r'extern const f32 (lbl_8047BF6[08]);', r'extern f32 \1;', s)
edit('src/game/menu/menuCB_BattleStart.c', bs_floats)
# C++ reads the header's K&R "menuClose()" / "menuOpen()" as taking no arguments
edit('src/game/dbgMenu_r61_prefix_80132C6C.cpp', lambda s: s.replace('        menuClose(0xab);', '        ((void (*)(int))menuClose)(0xab);').replace('id = menuOpen(2, 1);', 'id = ((s32 (*)(int, int))menuOpen)(2, 1);'))
# ... and this one is declared const in a block and non-const at file scope later on
edit('src/game/menu/menuCB_BattleStart.c', lambda s: s.replace('    extern const f32 lbl_8047BFA8;\n', '    extern f32 lbl_8047BFA8;\n', 1))
# fightTrainerSortTemoti: fightTrainerCreateTemotiFightPokemon clears 6 words of the array it is
# given (one per party slot), the caller's holds 5. On PowerPC the sixth fell on a dead slot; clang
# keeps the array's own address there, so the next call got NULL (the story's first battle).
edit('src/game/fight_range_80211A00.c', lambda s: s.replace('  u32 auStack_310 [5];\n', '  u32 auStack_310 [6];\n'))
# menuRuleCheckPokemon: pokemonBiosCopy fills 0x138 bytes (the size of a Pokemon) and the buffer held
# 0x130. Retail's frame has 0x138 below the saved registers, so the end landed in alignment padding;
# clang puts other locals or a stack protector's canary there.
edit('src/game/menu/menu_exact_80076334.c', lambda s: s.replace('    u8 copy[0x130];\n', '    u8 copy[0x138];\n'))
# windowGetCursor returns a 2-byte struct. MWCC leaves it in r3's high half, and its callers
# (menuFightDrawPP, menuFightDrawType) declare a u32 and shift it down; clang returns it in the low
# half, so they saw row 0 and the move menu showed the first move's PP and type on every row.
edit('src/game/window_residual_body.c', lambda s: s.replace('WindowCursorValue windowGetCursor(s32 param) {', 'u32 windowGetCursor(s32 param) {')
     .replace('        result = none;\n    }\n    return result;\n}\n\n/* windowCheckCursor', '        result = none;\n    }\n    return (u32)result.cursor << 16;\n}\n\n/* windowCheckCursor'))
# fight_range_80211A00.c: pokemonGetStatus is declared void* in an earlier block here
edit('src/game/fight_range_80211A00.c', lambda s: s.replace('t4 = fn_8012640C(t1, 0, 0x80, g) & 0xFF;', 't4 = (u32)fn_8012640C(t1, 0, 0x80, g) & 0xFF;'))
# ... and the item accessors void in earlier blocks: name the chain with its real types
edit('src/game/fight_range_80211A00.c', lambda s: s.replace('    p = fn_80143A94(fn_80143DFC(fn_801440A0(itemId)));',
    '    { extern u8* itemDataBiosGetPtr__c9101(u16); extern u8 itemDataBiosGetItemEffectParam__c9102(u8*); extern u8* itemParamGetPtr__c9103(u8);\n'
    '      p = itemParamGetPtr__c9103(itemDataBiosGetItemEffectParam__c9102(itemDataBiosGetPtr__c9101(itemId))); }', 1))
# Busy-wait loops with an empty body (`while (flag) {}` / `while (flag);`) wait for an
# interrupt or another thread to change memory. Natively the optimizer may read the flag
# once; colo_spin() (an opaque call, and an interrupt safe point) makes each turn re-read it.
def spin_loops(s):
    if 'while' not in s: return s
    out, i = [], 0
    for m in re.finditer(r'\bwhile\s*\(', s):
        if m.start() < i: continue
        # a do-while's tail is not a loop of its own
        j = m.start() - 1
        while j >= 0 and s[j] in ' \t\r\n': j -= 1
        if j >= 0 and s[j] == '}': continue
        k, depth = m.end(), 1
        while k < len(s) and depth:
            depth += {'(': 1, ')': -1}.get(s[k], 0); k += 1
        mm = re.match(r'\s*(\{\s*\}|;)', s[k:])
        if not mm: continue
        out.append(s[i:k]); out.append(' { colo_spin(); }'); i = k + mm.end()
    out.append(s[i:])
    return ''.join(out)
for sub in ('src/game', 'src/musyx', 'src/hsd', 'src/dolphin/thp', 'src/rel'):
    for root, dirs, files in os.walk(os.path.join(M, sub)):
        for f in files:
            if f.endswith(('.c', '.cpp')):
                edit(os.path.relpath(os.path.join(root, f), M), spin_loops)
# Plain `inline` definitions get an external copy, as with CodeWarrior (-fgnu89-inline in
# tools/cflags.py); the four unrelated functions named inline_fn stay with their own units.
for root, dirs, files in os.walk(os.path.join(M, 'src')):
    for f in files:
        if f.endswith(('.c', '.cpp')):
            edit(os.path.relpath(os.path.join(root, f), M), lambda s: re.sub(r'^inline(\s+[\w\s\*]+?\binline_fn\s*\()', r'static inline\1', s, flags=re.M) if 'inline_fn' in s else s)
# CodeWarrior evaluates the right operand first here, so GSinputButtonsChanged found the
# controller still in r3; clang evaluates left to right
edit('src/game/menu/menuCB_range_80062948.c', lambda s: s.replace('buttons = fn_800F7BC4(controller) & GSinputButtonsChanged();', 'buttons = fn_800F7BC4(controller) & ((u32 (*)(s32))GSinputButtonsChanged)(controller);'))
# `extern s64 OSDisableInterrupts(void)` read as `>> 32`: on PowerPC the word comes back in r3,
# the high half of a 64-bit return; natively that expression is 0 and interrupts stay off
for f in ('src/game/gs_range_8017A5FC.c', 'src/game/fsys/fsys_file_candidate_8017C414.c'):
    edit(f, lambda s: s.replace('extern s64 OSDisableInterrupts(void);', 'extern s32 OSDisableInterrupts(void);').replace('(u32)(OSDisableInterrupts() >> 32)', '(u32)OSDisableInterrupts()'))
# psGenerateParticle takes a u64 kind; generator.c declares it as two u32 (0, kind), which on
# PowerPC fills the same register pair but on x86-64 shifts every later argument
edit('src/game/generator.c', lambda s: s.replace('extern void* psGenerateParticle(u8 linkNo, u8 bank, u32 id, u32 kind,', 'extern void* psGenerateParticle(u8 linkNo, u8 bank, u64 kind,').replace('gen->bank, 0, gen->kind', 'gen->bank, (u64)gen->kind'))
# CodeWarrior passes a struct argument by reference: menuDrawRectOutline takes the colour's
# address, which these callers wrote as a by-value MenuStatusColor
edit('src/game/gbaCommunication.c', lambda s: s.replace('extern void menuDrawRectOutline(s32 x, s32 y, s32 w, s32 h, MenuStatusColor color);', 'extern void menuDrawRectOutline(s32 x, s32 y, s32 w, s32 h, MenuStatusColor* color);').replace('*(s16*)(sprite + 0x56), learn);', '*(s16*)(sprite + 0x56), &learn);').replace('*(s16*)(sprite + 0x56), cursor);', '*(s16*)(sprite + 0x56), &cursor);'))
# test aid: report message-control callbacks that hand back something that is not a pointer
edit('src/game/gs_msg.c', lambda s: s.replace("""        result = entry->callback(work);
        mode = entry->mode;
""", """        result = entry->callback(work);
        mode = entry->mode;
        { extern void colo_msgctrl_check(u32, u32, u32, u32); colo_msgctrl_check(control, (u32)entry->callback, mode, result); }
""", 1) if 'colo_msgctrl_check' not in s else s)

# HD text (host/hdtext.c): _msgMakeTexture tells the port each glyph it copied into the glyph
# cache, and where, so the port's 4x copy of the cache gets the glyph's HD version.
edit('src/game/gs_msg.c', lambda s: s.replace(
    '    curX = lbl_80478B08->atlasX;\n    curY = lbl_80478B08->atlasY;\n',
    '    curX = lbl_80478B08->atlasX;\n    curY = lbl_80478B08->atlasY;\n'
    '    { extern void colo_msg_glyph(u32 src, s32 w, s32 h, s32 x, s32 y); colo_msg_glyph((u32)arg1, arg2, arg3, curX, curY); }\n', 1)
    if 'colo_msg_glyph' not in s else s)

# Widescreen (host/widescreen.c): a port-only command, 92, recorded around the battle status
# panels and the title's portraits, turns the renderer's edge placement on and off as the
# frame's recorded drawing is played back.
edit('src/game/gs_gfx_range_800D3FA4.c', lambda s: s.replace(
    'u32* gfxPlayCommands(u32* command)\n{', 'extern void colo_edge_anchor(u32 on);\nu32* gfxPlayCommands(u32* command)\n{', 1).replace(
    '            fn_800DB900(argument, data, (s8)data[24]);\n        }\n        break;\n    }\n',
    '            fn_800DB900(argument, data, (s8)data[24]);\n        }\n        break;\n    case 92:\n        p += 1;\n'
    '        colo_edge_anchor(p[-1]); break;\n    }\n', 1)
    if 'colo_edge_anchor' not in s else s)

# HD fonts (host/hdfont.c, hdtext.c): a glyph drawn from Inter can reach past the original glyph's
# cell, so the port gives it padding (texels on each side, from colo_msg_glyph_pad; none when HD
# text is off or the glyph is not drawn) and _msgMakeTexture makes the glyph's cache cell and its quad
# that much larger: the cell is placed and cleared at its full size, the original bitmap goes in it
# at the padding's offset, the quad starts that many texels up and left, and a cell taller than the
# row is given the row's height (and starts the cache over rather than run past its bottom). The
# glyph's advance is its caller's, so the layout does not change.
def _hdtext_pad(s):
    if 'colo_msg_glyph_pad' in s:
        return s
    fn = s.index('void _msgMakeTexture(u8* arg0, const u8* arg1, s16 arg2, s16 arg3, s16 arg4)\n{')
    end = s.index('\n}\n', fn) + 3
    f = s[fn:end]
    def rep(f, old, new):
        assert f.count(old) == 1, ('gs_msg.c: _msgMakeTexture changed', old)
        return f.replace(old, new)
    f = rep(f, '    f32 v1;\n\n    mgr = (u8 *)lbl_80478B08;\n',
            '    f32 v1;\n'
            '    s16 coloW = arg2, coloH = arg3, coloL, coloT;   /* the glyph; its cell has padding */\n'
            '    {\n'
            '        extern u32 colo_msg_glyph_pad(u32 src, s32 w, s32 h);\n'
            '        u32 pad = colo_msg_glyph_pad((u32)arg1, arg2, arg3);\n'
            '        coloL = (s16)(pad & 0xFF);\n'
            '        coloT = (s16)((pad >> 8) & 0xFF);\n'
            '        arg2 = (s16)(arg2 + coloL + ((pad >> 16) & 0xFF));\n'
            '        arg3 = (s16)(arg3 + coloT + (pad >> 24));\n'
            '        arg4 = (s16)(arg4 - coloT);\n'
            '    }\n\n'
            '    mgr = (u8 *)lbl_80478B08;\n')
    f = rep(f, '        *(u8 *)(mgr + 0x1C) = arg0[0x23];\n    }\n',
            '        *(u8 *)(mgr + 0x1C) = arg0[0x23];\n    }\n'
            '    if (arg3 != coloH) {\n'
            '        if (lbl_80478B08->unk1C < arg3) lbl_80478B08->unk1C = (u8)arg3;\n'
            '        if (lbl_80478B08->atlasY + arg3 + 1 >= 0x200) lbl_80478B08->atlasY = 1;\n'
            '    }\n')
    f = rep(f, '    for (row = 0, srcOffset = 0; row < arg3; row++) {\n        rowPos = lbl_80478B08->atlasY + row;\n',
            '    for (row = 0, srcOffset = 0; row < coloH; row++) {\n        rowPos = lbl_80478B08->atlasY + coloT + row;\n')
    f = rep(f, '        for (xPos = 0; xPos < arg2; xPos += 2) {\n            destOffset = lbl_80478B08->atlasX + xPos;\n',
            '        for (xPos = 0; xPos < coloW; xPos += 2) {\n            destOffset = lbl_80478B08->atlasX + coloL + xPos;\n')
    f = rep(f, '        srcOffset = srcOffset + widthRounded;\n', '        srcOffset = srcOffset + ((coloW + 1) & ~1) / 2;\n')
    f = rep(f, 'colo_msg_glyph((u32)arg1, arg2, arg3, curX, curY);', 'colo_msg_glyph((u32)arg1, coloW, coloH, curX, curY);')
    f = rep(f, '    drawX0 = (s16)baseX;\n', '    drawX0 = (s16)(baseX - (f32)coloL * scaleX);\n')
    return s[:fn] + f + s[end:]
edit('src/game/gs_msg.c', _hdtext_pad)
