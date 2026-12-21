"""Adapt befix's Apple arm64 va_start to AAPCS64 while retaining its x32 va_arg IR.

The game stack must live in the guest window, as with every befix arm64 build.
The synthetic register area has eight GP slots then eight 16-byte FP slots.
"""
import re


def lower(text):
    lines = text.splitlines()
    out = []
    i = 0
    while i < len(lines):
        m = re.match(r'  (%[-\w.]+) = alloca i64, align 8$', lines[i])
        if m and i + 1 < len(lines) and lines[i + 1] == '  call void @llvm.va_start.p0(ptr %s)' % m[1]:
            block = lines[i:i + 11]
            dst = re.fullmatch(r'  store i32 48, ptr (%[-\w.]+), align 4', block[4]) if len(block) == 11 else None
            if not dst or not re.fullmatch(r'  store i32 0, ptr %[-\w.]+, align 4', block[10]):
                raise ValueError('Unrecognized befix va_start sequence')
            p, d = m[1] + '.android', dst[1]
            def emit(s): out.append('  ' + s.replace('$', p))
            emit('$ = alloca [32 x i8], align 8')
            emit('$regs = alloca [192 x i8], align 16')
            emit('call void @llvm.va_start.p0(ptr $)')
            emit('$stack = load ptr, ptr $, align 8')
            for name, offset, ty in [('gp', 8, 'ptr'), ('fp', 16, 'ptr'), ('go', 24, 'i32'), ('fo', 28, 'i32')]:
                emit('$%sp = getelementptr i8, ptr $, i32 %d' % (name, offset))
                emit('$%s = load %s, ptr $%sp, align %d' % (name, ty, name, 8 if ty == 'ptr' else 4))
            for kind, off, end in [('gp', 'go', 64), ('fp', 'fo', 192)]:
                emit('$%sidx = add i32 $%s, %d' % (kind, off, end))
                emit('$%ssrc = getelementptr i8, ptr $%s, i32 $%s' % (kind, kind, off))
                emit('$%sdst = getelementptr i8, ptr $regs, i32 $%sidx' % (kind, kind))
                emit('$%sn = sub i32 0, $%s' % (kind, off))
                emit('call void @llvm.memcpy.p0.p0.i32(ptr $%sdst, ptr $%ssrc, i32 $%sn, i1 false)' % (kind, kind, kind))
            emit('$stack32 = ptrtoint ptr $stack to i32')
            emit('$regs32 = ptrtoint ptr $regs to i32')
            for index, value in enumerate(['$gpidx', '$fpidx', '$stack32', '$regs32']):
                emit('$out%d = getelementptr i8, ptr %s, i32 %d' % (index, d, index * 4))
                emit('store i32 %s, ptr $out%d, align 4' % (value, index))
            i += 11
            continue
        line = lines[i]
        if 'call void @llvm.va_start' in line:
            raise ValueError('Unrecognized va_start outside befix adapter')
        line = re.sub(r'(%fits_in_gp\d* = icmp ule i32 %gp_offset\d*, )40\b', r'\g<1>56', line)
        line = re.sub(r'(%fits_in_fp\d* = icmp ule i32 %fp_offset\d*, )160\b', r'\g<1>176', line)
        out.append(line)
        i += 1
    result = '\n'.join(out) + '\n'
    if '@llvm.memcpy.p0.p0.i32(' in result and 'declare void @llvm.memcpy.p0.p0.i32(' not in result:
        result += 'declare void @llvm.memcpy.p0.p0.i32(ptr, ptr, i32, i1)\n'
    return result
