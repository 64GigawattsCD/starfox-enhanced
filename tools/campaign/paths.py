"""Conservative native PATH importer, using exported opcode names for EX/retail.

Movement/wait parameters are editable; branch and native property addresses stay
opaque. Unknown or dynamic control flow is reported instead of guessed.
"""
from native import offset
from project import require

# Lengths and pointer locations mirror PathVm's semantic handlers. The exported
# P_* values are authoritative; EX inserts opcodes into the retail numbering.
LENGTHS = {}
def group(length, names):
    LENGTHS.update((name, length) for name in names.split())
group(1, 'RELTOPLAYERON RELTOPLAYEROFF ALWAYSGENVECSON ALWAYSGENVECSOFF END REMOVE '
      'SPACESHIPON SPACESHIPOFF ZACOON ZACOOFF LINK DAMAGE SMOKEON SMOKEOFF '
      'INVINCIBLEON INVINCIBLEOFF ZREMOVEON ZREMOVEOFF FIRE FIRECANHIT FIREATPLAYER '
      'FIREATPLAYERCANHIT FIREATSHAPE FIREATSHAPECANHIT LINKCHILD RETURN NEXT INEXT '
      'BREAKC INVISIBLEON INVISIBLEOFF COLLISIONSON COLLISIONSOFF IFNOT SHADOWON SHADOWOFF WAIT1 IMMUNE PARTICLE')
group(2, 'WAIT SETVEL INITANIM FRIEND MSG MSG2 MSGWITHMETER WEAPON FLAGMOTHER '
      'SOUND SOUND2 PUSHB PUSHW PULLB PULLW DOQ DOALVARB DOALVARW REMOVECHILD '
      'SET0B SET0W INCB INCW DECB DECW ADDROTX ADDROTY ADDROTZ ADDWORLDX ADDWORLDY ADDWORLDZ')
group(3, 'ADDB ACHASEB WAITACHASEB SETB GOTO IGOTO ACCEL ADDANIM SHAPEDEAD '
      'LEFTOFPLAYER RIGHTOFPLAYER ABOVEPLAYER BELOWPLAYER BEHINDPLAYER RANDOMGOTO '
      'PLAYERDEAD IFFLAG GOSUB DO BREAK ALWAYSOFF FORCE SETVBB SETVBW SETVWW SETVWB '
      'ADDVBB ADDVBW ADDVWW ADDVWB NEGB NEGW DIV2B DIV2W ADDWS SCORE FINDSHAPE FINDNEXTSHAPE')
group(4, 'LOOP ADDW ACHASEW WAITACHASEW SETW IFLEVEL NOTFRIEND ALWAYS SETSTRAT '
      'SETRANDOMB IFHITFLAG IMPORTB IMPORTW EXPORTB EXPORTW IFZEROB IFZEROW IFNOTZEROB IFNOTZEROW')
group(5, 'DISTLESS SHAPEDISTLESS IFSAMEB SETRANDOMW')
group(6, 'IFSAMEW IFBETWEENB')
group(8, 'IFBETWEENW')
group(7, 'QSPAWN')
group(13, 'SPAWN SPAWNLINK')
group(14, 'SPAWNCHILD')
BRANCH = {name:1 for name in ('GOTO IGOTO SHAPEDEAD LEFTOFPLAYER RIGHTOFPLAYER ABOVEPLAYER '
          'BELOWPLAYER BEHINDPLAYER RANDOMGOTO PLAYERDEAD IFFLAG GOSUB BREAK ALWAYS ALWAYSOFF IFHITFLAG').split()}
BRANCH.update({name:2 for name in 'LOOP IFLEVEL NOTFRIEND IFZEROB IFZEROW IFNOTZEROB IFNOTZEROW'.split()})
BRANCH.update({name:3 for name in 'DISTLESS SHAPEDISTLESS IFSAMEB SPAWN SPAWNLINK SPAWNCHILD QSPAWN'.split()})
BRANCH.update(IFSAMEW=4, IFBETWEENB=4, IFBETWEENW=6)
TERMINAL = {'END', 'REMOVE', 'RETURN', 'SETSTRAT'}
JUMP = {'GOTO', 'IGOTO', 'BREAK'}

def fields_for(name, raw):
    result = []
    def field(label, at, width=1, signed=False, scale=1):
        result.append({'id':label, 'offset':at, 'width':width, 'signed':signed, 'scale':scale,
                       'value':int.from_bytes(raw[at:at+width], 'little', signed=signed)*scale})
    if name == 'WAIT':
        field('wait-ticks', 1)
    elif name == 'SETVEL':
        field('velocity', 1, signed=True)
    elif name in ('LOOP', 'DOQ'):
        field('loop-count', 1)
    elif name == 'DO':
        field('loop-count', 1, 2)
    elif name.startswith('ADDROT'):
        field('rotation-delta', 1, signed=True)
    elif name.startswith('ADDWORLD'):
        field('world-delta', 1, signed=True)
    elif name in ('DISTLESS', 'SHAPEDISTLESS'):
        field('distance-threshold', 1, 2)
    elif name == 'IFLEVEL':
        field('level-number', 1)
    elif name in ('IFSAMEB', 'IFSAMEW'):
        field('compare-value', 2, 1 if name.endswith('B') else 2)
    elif name in ('IFBETWEENB', 'IFBETWEENW'):
        width = 1 if name.endswith('B') else 2
        field('exclusive-low', 2, width)
        field('inclusive-high', 2+width, width)
    elif name in ('SPAWN', 'SPAWNLINK', 'SPAWNCHILD'):
        for label, at in [('rotation-x',5), ('rotation-y',6), ('rotation-z',7), ('health',8), ('damage',9)]:
            field(label, at)
        for label, at in [('x-relative',10), ('y-relative',11), ('z-relative',12)]:
            field(label, at, signed=True, scale=4)
    elif name == 'QSPAWN':
        field('health', 5);field('damage', 6)
    elif name == 'WEAPON':
        field('weapon-id', 1)
    elif name == 'SCORE':
        field('score', 1, 2)
    # Dialogue references, sound references and arbitrary native property
    # writes stay read-only until their typed adapters validate the targets.
    return result

def import_paths(image, symbols, roots):
    bases = set(symbols.get('PATHS', []))
    require(len(bases) == 1, 'paths', 'missing or ambiguous PATHS base')
    base = offset(bases.pop(), len(image))
    decoding = {}
    for name in LENGTHS:
        values = set(symbols.get('P_' + name, []))
        if not values:
            continue
        require(len(values) == 1, name, 'ambiguous opcode constant')
        opcode = values.pop()
        require(0 <= opcode <= 255 and opcode not in decoding, name, 'invalid or colliding opcode constant')
        decoding[opcode] = name
    pending = []
    for root in roots:
        name = root.upper()
        if not name.startswith('PATH_'):
            name = 'PATH_' + name
        values = set(symbols.get(name, []))
        require(len(values) == 1, name, 'missing or ambiguous path entry')
        entry = values.pop()
        require(0 <= entry <= 65535, name, 'path offset outside 16-bit range')
        pending.append(entry)
    records, covered, warnings = {}, {}, []
    while pending:
        pc = pending.pop()
        if pc in records:
            continue
        require(pc not in covered, 'path', f'branch enters an instruction at offset {pc}')
        at = base + pc
        require(at < len(image), 'path', 'instruction outside base image')
        name = decoding.get(image[at])
        length = LENGTHS[name] if name else 1
        require(pc+length <= 65536 and at+length <= len(image), 'path', 'instruction crosses the path address limit')
        require(all(i not in covered for i in range(pc, pc+length)), 'path', 'overlapping instruction spans')
        raw = image[at:at+length]
        records[pc] = {'id':f'path-{at:06x}-' + (name.lower().replace('_','-') if name else 'opaque'),
                       'offset':at, 'source':raw.hex(), 'fields':fields_for(name, raw) if name else []}
        covered.update((i, pc) for i in range(pc, pc+length))
        if not name:
            warnings.append(f'path offset {pc}: opaque opcode {image[at]}; branch discovery stops')
            continue
        if name in TERMINAL:
            continue
        if name in BRANCH:
            pos = BRANCH[name]
            pending.append(int.from_bytes(raw[pos:pos+2], 'little'))
        if name not in JUMP:
            require(pc+length < 65536, 'path', 'fallthrough wraps the path address limit')
            pending.append(pc+length)
    return [records[pc] for pc in sorted(records)], warnings
