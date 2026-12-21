#!/usr/bin/env python3
"""Rewrite a game unit's x32 assembly (written for ELF) for a Windows (COFF) object.

The game is compiled for x32 (x86-64 instructions, 32-bit pointers), which only exists as an
ELF target; the instructions are what a Windows host runs too, so only the assembler
directives change:
* sections: .text/.data/.bss stay, read-only data goes to .rdata, COMDAT groups become
  COFF comdat sections (`discard`, with global symbols; plan_groups), colo_fixups (the startup pointer fixups, see befix.py)
  goes between the markers host/main.c puts around it;
* ELF-only directives (.type, .size, .hidden, .cfi_*, .addrsig, .note.GNU-stack, .ident)
  are dropped: the game's functions get no Windows unwind tables, so the host never walks
  or unwinds through game frames (host/crash.c reports them from their return addresses);
* calls the x86 backend makes on its own to C library functions (memcpy for a large copy,
  fmod for frem) use the System V convention: they go to colo_sysv_<name> (host/win64.c).

Usage: coffasm.py IN.s OUT.s
"""
import re, sys

# the names befix.py --win64 moves explicit uses away from (WIN_LIBCALL there)
LIBCALL = {'memcpy', 'memmove', 'memset', 'fmod', 'fmodf', 'floor', 'floorf', 'ceil', 'ceilf', 'trunc', 'truncf',
           'round', 'roundf', 'rint', 'rintf', 'nearbyint', 'nearbyintf', 'sqrt', 'sqrtf', 'exp2', 'exp2f',
           'ldexp', 'ldexpf', 'fmin', 'fminf', 'fmax', 'fmaxf', 'fma', 'fmaf', 'lround', 'lroundf', 'llround', 'llroundf'}
LIBCALL_RE = re.compile(r'(?<![\w.$@])(' + '|'.join(sorted(LIBCALL, key=len, reverse=True)) + r')(?![\w.$])')

DROP = ('.type', '.size', '.hidden', '.protected', '.internal', '.ident', '.addrsig', '.addrsig_sym', '.file', '.loc',
        '.cfi_', '.local')


SECTION = re.compile(r'^\.section\s+("?[^",]+"?)\s*(?:,\s*"([^"]*)"\s*(?:,\s*(.*))?)?$')


def group_of(flags, rest):
    """the COMDAT group an ELF .section's arguments name, or None"""
    m = re.match(r'^@\w+(?:,\s*(\d+))?(?:,\s*(\S+),\s*comdat)?$', rest.strip()) if rest else None
    if m and m.group(2): return m.group(2)
    if 'G' in flags and rest:
        parts = [p.strip() for p in rest.split(',')]
        return parts[-2] if parts[-1] == 'comdat' else parts[-1]
    return None


# An ELF COMDAT group may hold several sections (C++ inline functions, XD's: a function's .text and its
# switch's jump table in .rodata, both in the function's group), and goes or stays as one. A COFF comdat is
# one section, keyed by a symbol it defines; a second section with the same key is "two sections have the
# same comdat". So the section that defines the group's key is the comdat, and each other section of the group:
# * defining a symbol of its own that other objects may name (a global or weak label) is its own comdat,
#   keyed by that symbol;
# * read-only, with only local labels (a jump table, a constant), goes into the key's section itself, as GCC puts
#   a comdat function's jump table in its text: so it is kept or discarded with it whatever the linker;
# * otherwise (writable, local labels only: not seen yet) is associative to the key's section.
def plan_groups(src):
    """{(ELF section name, group): (COFF base, flags, key)} for the sections of groups"""
    exported = set(re.findall(r'^\s*\.(?:globl|weak)\s+(\S+)', src, re.M))
    order, labels, info = [], {}, {}
    cur = None
    for l in src.split('\n'):
        s = l.split('#')[0].strip()
        m = SECTION.match(s)
        if m:
            name, flags, rest = m.group(1).strip('"'), m.group(2) or '', m.group(3)
            g = group_of(flags, rest)
            cur = (name, g) if g else None
            if cur and cur not in labels:
                order.append(cur); labels[cur] = []; info[cur] = (flags, rest)
            continue
        if s in ('.text', '.data', '.bss') or s.startswith('.rodata'):
            cur = None; continue
        if cur and s.endswith(':') and not s.startswith('.L'):
            labels[cur].append(s[:-1].strip('"'))
    plan = {}
    for g in dict.fromkeys(gg for _, gg in order):
        secs = [k for k in order if k[1] == g]
        lead = next((k for k in secs if g in labels[k]), secs[0])
        # (a group whose name no section defines, as clang's C5 constructor groups: keyed by its first symbol)
        key = g if g in labels[lead] else next((x for x in labels[lead] if x in exported), g)
        lbase, lf = coff_kind(lead[0], *info[lead])
        plan[lead] = (lbase, lf, 'discard', key)
        for k in secs:
            if k == lead: continue
            base, f = coff_kind(k[0], *info[k])
            own = next((x for x in labels[k] if x in exported), None)
            if own: plan[k] = (base, f, 'discard', own)
            elif 'w' not in f: plan[k] = (lbase, lf, 'discard', key)
            else: plan[k] = (base, f, 'associative', key)
    return plan


def coff_kind(name, flags, rest):
    """the COFF section an ELF one goes to, and its flags"""
    if name == 'colo_fixups':
        base, f = '.rdata$colo_fixups_m', 'dr'
    elif name == 'colo_ctors':   # (befix.py: the C++ static constructors, run by host/main.c)
        base, f = '.rdata$colo_ctors_m', 'dr'
    elif 'x' in flags:
        base, f = '.text', 'xr'
    elif name.startswith(('.bss', '.tbss', '.sbss')) or '@nobits' in (rest or ''):
        base, f = '.bss', 'bw'
    elif 'w' in flags:
        base, f = '.data', 'dw'
    else:
        base, f = '.rdata', 'dr'
    return base, f


def section(name, flags, rest, plan):
    """an ELF .section to its COFF form"""
    group = group_of(flags, rest)
    if group:
        base, f, sel, key = plan.get((name, group)) or coff_kind(name, flags, rest) + ('discard', group)
        if sel == 'associative':   # (named for its own kind: one name for two kinds of section is an error too)
            return '\t.section\t%s$%s,"%s",associative,%s' % (base, key, f, key)
        return '\t.section\t%s$%s,"%s",discard,%s' % (base, key, f, key)
    base, f = coff_kind(name, flags, rest)
    return '\t.section\t%s,"%s"' % (base, f)


GOT = re.compile(r'([\w.$]+|"[^"]+")@GOTPCREL\(%rip\)')
GOT_IMM = re.compile(r'^(\s*)(movl|addl|subl|cmpl|andl|orl|xorl)\s+([\w.$]+|"[^"]+")@GOTPCREL\(%rip\),\s*(%\w+)\s*$')


def convert(src):
    out = []
    local = set(re.findall(r'^\s*\.local\s+(\S+)', src, re.M))
    plan = plan_groups(src)
    # ELF gives a group's symbol (an inline function, a vtable) weak binding; in COFF the comdat does what that
    # did, and its symbol is an ordinary global, as clang writes it for Windows itself. Weak, it would be a weak
    # external aliased to a name of this object's own, which neither keys the comdat nor is one definition.
    keys = {key for _, _, sel, key in plan.values() if sel == 'discard'}
    got = {}   # symbol -> its GOT slot here (a 4-byte word holding the address)
    for l in src.split('\n'):
        # x32 code reads the address of a global it may not define from the GOT
        # (`movl sym@GOTPCREL(%rip), %eax`); the link puts everything below 4 GiB at fixed
        # addresses, so the address is a constant: an immediate, or a slot in this object
        if '@GOTPCREL' in l:
            m = GOT_IMM.match(l)
            if m:
                l = '%s%s\t$%s, %s' % (m.group(1), m.group(2), m.group(3), m.group(4))
            else:
                l = GOT.sub(lambda mm: '%s(%%rip)' % got.setdefault(mm.group(1), '.Lcolo.got.%d' % len(got)), l)
        s = l.strip()
        if not s or s.startswith('#'):
            out.append(l); continue
        if s.startswith(DROP):
            continue
        m = re.match(r'^\.weak\s+(\S+)(.*)$', s)
        if m and m.group(1) in keys:
            out.append('\t.globl\t%s%s' % (m.group(1), m.group(2))); continue
        m = SECTION.match(s)
        if m:
            name = m.group(1).strip('"')
            if name.startswith(('.note', '.llvm_addrsig', '.debug', '.comment', '.eh_frame')) or name == '.llvm.metadata':
                continue
            out.append(section(name, m.group(2) or '', m.group(3), plan)); continue
        if s in ('.text', '.data', '.bss'):
            out.append('\t' + s); continue
        if s == '.rodata' or s.startswith('.rodata'):
            out.append('\t.section\t.rdata,"dr"'); continue
        m = re.match(r'^\.comm\s+([^,]+),\s*(\d+)(?:,\s*(\d+))?$', s)
        if m:
            name, size, al = m.group(1), int(m.group(2)), int(m.group(3) or 1)
            if name in local:
                p2 = max(al.bit_length() - 1, 0)
                out.append('\t.lcomm\t%s,%d,%d' % (name, size, 1 << p2)); continue
            out.append('\t.comm\t%s,%d,%d' % (name, size, max(al.bit_length() - 1, 0))); continue
        # the x86 backend's own C library calls (System V)
        m = re.match(r'^(call[lq]?|jmp[lq]?)\s+(\S+)$', s)
        if m:
            t = m.group(2).replace('@PLT', '')
            if t in LIBCALL: t = 'colo_sysv_' + t
            out.append('\t%s\t%s' % (m.group(1), t)); continue
        if '@PLT' in l: l = l.replace('@PLT', '')
        if LIBCALL_RE.search(s) and not s.endswith(':') and not s.startswith(('.globl', '.weak')):
            # a libcall's address taken by the backend (rare): System V as well
            l = LIBCALL_RE.sub(lambda mm: 'colo_sysv_' + mm.group(1), l)
        out.append(l)
    if got:
        out.append('\t.section\t.rdata,"dr"')
        out.append('\t.p2align\t2')
        for sym, slot in got.items():
            out.append('%s:\n\t.long\t%s' % (slot, sym))
    return '\n'.join(out) + '\n'


if __name__ == '__main__':
    inp, outp = sys.argv[1], sys.argv[2]
    text = convert(open(inp).read())
    open(outp, 'w', newline='\n').write(text)
