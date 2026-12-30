"""Assemble bounded authored native path programs from typed, named steps."""
from project import require, obj, array, ident, integer
from native import offset

WEAPONS={name:'WEAPON_'+name.upper() for name in (
    'slowelaser','relslowelaserhome','relslowelaser','hmissile1','chickhmissile1',
    'missile1','plasma','shortplasma','hplasma','ovalbeam','ringlaser')}

# Native command templates: opcode export, operand descriptors. Branch operands
# are resolved to PATHS-relative offsets after instruction layout is fixed.
OPS = {
    'weapon': ('P_WEAPON', [('name',1,False)]),
    'set-health': ('P_SETB', [('value', 1, False), ('@AL_HP', 1, False)]),
    'if-health-at-most': ('P_IFBETWEENB', [('@AL_HP', 1, False), ('@0', 1, False), ('value', 1, False), ('target', 2, False)]),
    'wait': ('P_WAIT', [('ticks', 1, False)]),
    'velocity': ('P_SETVEL', [('value', 1, True)]),
    'move-x': ('P_ADDWORLDX', [('delta', 1, True)]),
    'move-y': ('P_ADDWORLDY', [('delta', 1, True)]),
    'move-z': ('P_ADDWORLDZ', [('delta', 1, True)]),
    'rotate-x': ('P_ADDROTX', [('delta', 1, True)]),
    'rotate-y': ('P_ADDROTY', [('delta', 1, True)]),
    'rotate-z': ('P_ADDROTZ', [('delta', 1, True)]),
    'jump': ('P_GOTO', [('target', 2, False)]),
    'if-distance-less': ('P_DISTLESS', [('distance', 2, False), ('target', 2, False)]),
    'fire-forward': ('P_FIRE', []),
    'fire-at-player': ('P_FIREATPLAYER', []),
    'collisions-on': ('P_COLLISIONSON', []),
    'collisions-off': ('P_COLLISIONSOFF', []),
    'remove-behind-on': ('P_ZREMOVEON', []),
    'remove-behind-off': ('P_ZREMOVEOFF', []),
    'relative-to-player-on': ('P_RELTOPLAYERON', []),
    'relative-to-player-off': ('P_RELTOPLAYEROFF', []),
    'end': ('P_END', []),
    'remove': ('P_REMOVE', []),
}

def validate(program):
    obj(program, 'format_version id target commands'+''.join(' '+key for key in ('defeat_signal','boss_meter','boss_component') if type(program) is dict and key in program), 'program')
    if 'defeat_signal' in program:
        require(program['defeat_signal'] is True,program['id'],'defeat_signal must be true when present')
    if 'boss_meter' in program:
        integer(program['boss_meter'],1,127,program['id']+'.boss_meter')
        require(program.get('defeat_signal') is True,program['id'],'boss_meter requires defeat_signal')
    if 'boss_component' in program:
        integer(program['boss_component'],0,1,program['id']+'.boss_component')
        require('boss_meter' in program,program['id'],'boss_component requires boss_meter')
    require(type(program['format_version']) is int and program['format_version']==1,
            'program', 'unsupported path program version')
    ident(program['id'], 'program.id')
    require(type(program['target']) is str and program['target'].startswith('PATH_')
            and program['target'][5:].replace('_','').isalnum(), 'program.target',
            'select an exported PATH_ entry')
    commands = program['commands']
    array(commands, program['id'], 512)
    require(commands, program['id'], 'program is empty')
    labels = {}
    for index, command in enumerate(commands):
        require(type(command) is dict and type(command.get('op')) is str and command['op'] in OPS,
                program['id'], 'unsupported path operation')
        _, operands = OPS[command['op']]
        obj(command, 'id op ' + ' '.join(o[0] for o in operands if not o[0].startswith('@')), program['id'])
        ident(command['id'], program['id']+'.step')
        require(command['id'] not in labels, program['id'], 'duplicate step ID')
        labels[command['id']] = index
        if command['op'] in ('set-health', 'if-health-at-most'):
            # Native collision damage skips negative signed-byte HP. Keep
            # authored health/phase values in the damageable range.
            integer(command['value'], 1, 127, command['id']+'.value')
            if command['op']=='set-health' and 'boss_meter' in program:
                require(command['value']<=program['boss_meter'],command['id'],'health exceeds boss meter maximum')
        for name, width, signed in operands:
            if name.startswith('@'):
                continue
            if name == 'target':
                ident(command[name], command['id']+'.target')
            elif name == 'name' and command['op']=='weapon':
                require(type(command[name]) is str and command[name] in WEAPONS,command['id'],'unsupported native weapon')
            else:
                integer(command[name], -(1 << (8*width-1)) if signed else 0,
                        (1 << (8*width-int(signed)))-1, command['id']+'.'+name)
    graph = {}
    for index, command in enumerate(commands):
        targets = []
        if 'target' in command:
            require(command['target'] in labels, command['id'], 'unknown branch target')
            targets.append(labels[command['target']])
        if command['op'] not in ('end','remove','jump'):
            require(index+1 < len(commands), command['id'], 'fallthrough would execute old source after the program')
            targets.append(index+1)
        graph[index] = targets
    reached, pending = set(), [0]
    while pending:
        index = pending.pop()
        if index not in reached:
            reached.add(index)
            pending.extend(graph[index])
    require(len(reached)==len(commands), program['id'], 'unreachable authored steps')
    pending=[(0,False)];visited=set()
    while pending:
        index,armed=pending.pop()
        if (index,armed) in visited:continue
        visited.add((index,armed))
        command=commands[index]
        require(armed or command['op'] not in ('fire-forward','fire-at-player'),
                command['id'],'every firing path must initialize a weapon')
        armed=armed or command['op']=='weapon'
        pending.extend((target,armed) for target in graph[index])
    # Removing positive waits must make the control graph acyclic. Every cycle
    # therefore advances native gameplay time, rather than exhausting the CPU budget.
    yielding = {i for i,c in enumerate(commands) if c['op']=='wait' and c['ticks']>0}
    colors = {}
    def visit(index):
        if index in yielding:
            return
        require(colors.get(index)!=1, commands[index]['id'], 'loop has no positive wait')
        if colors.get(index)==2:
            return
        colors[index]=1
        for target in graph[index]:
            visit(target)
        colors[index]=2
    for index in graph:
        visit(index)
    return program

def assemble(program, image, symbols):
    validate(program)
    def symbol(name):
        values=set(symbols.get(name, []))
        require(len(values)==1, name, 'missing or ambiguous native symbol')
        return values.pop()
    base=offset(symbol('PATHS'), len(image))
    start=symbol(program['target'])
    require(0<=start<65536, program['target'], 'invalid path entry offset')
    next_entries = [value for name,values in symbols.items() if name.startswith('PATH_')
                    for value in values if start<value<=65535]
    require(next_entries, program['target'], 'no following exported path entry bounds this slot')
    limit=min(next_entries)
    # A native WhenDead trigger signals only lethal damage, never disappearance.
    # MAPVAR4 is reserved by the serial authored-boss encounter adapter.
    signaled=program.get('defeat_signal',False)
    metered='boss_meter' in program
    component=program.get('boss_component')
    labels, length={}, 4 if signaled else 0
    for command in program['commands']:
        labels[command['id']]=start+length
        length += 1+sum(width for _,width,_ in OPS[command['op']][1])
    handler=start+length
    if signaled:
        length+=24 if component is not None else 35 if metered else 8
    require(length<=limit-start and base+start+length<=len(image), program['id'],
            f'program requires {length} bytes; native slot allows {limit-start}')
    code=bytearray()
    if signaled:
        trigger=(integer(symbol('TRIGGER_ALWAYS'),0,0,program['id']+'.meter trigger') if metered
                 else integer(symbol('TRIGGER_WHENDEAD'),12,12,program['id']+'.death trigger'))
        code.extend(bytes([integer(symbol('P_ALWAYS'),0,255,'P_ALWAYS')])+handler.to_bytes(2,'little')+bytes([trigger]))
    for command in program['commands']:
        name,operands=OPS[command['op']]
        opcode=symbol(name)
        require(0<=opcode<=255, name, 'invalid opcode constant')
        code.append(opcode)
        for field,width,signed in operands:
            if field.startswith('@'):
                token=field[1:]
                value=int(token) if token.isdecimal() else symbol(token)
            else:
                value=(labels[command[field]] if field=='target' else symbol(WEAPONS[command[field]])
                       if command['op']=='weapon' else command[field])
            integer(value, -(1 << (8*width-1)) if signed else 0,
                    (1 << (8*width-int(signed)))-1, command['id']+'.'+field)
            code.extend(value.to_bytes(width,'little',signed=signed))
    if signaled:
        scratch=integer(symbol('AL_SBYTE1'),0,255,'AL_SBYTE1')
        marker=integer(symbol('MAPVAR4'),0,0x1ffe if component is not None else 0x1fff,'MAPVAR4')+(component or 0)
        if component is not None:
            hp=integer(symbol('AL_HP'),0,255,'AL_HP')
            current=integer(symbol('MAPVAR2' if component==0 else 'MAPVAR3'),0,0x1ffe,'component sample')
            export=integer(symbol('P_EXPORTB'),0,255,'P_EXPORTB')
            ret=integer(symbol('P_RETURN'),0,255,'P_RETURN')
            code.extend(bytes([export,hp])+current.to_bytes(2,'little'))
            code.extend(bytes([integer(symbol('P_SETB'),0,255,'P_SETB'),0x80|program['boss_meter'],scratch,
                               export,scratch])+(current+1).to_bytes(2,'little'))
            code.extend(bytes([integer(symbol('P_IFZEROB'),0,255,'P_IFZEROB'),hp])+(handler+16).to_bytes(2,'little')+bytes([ret]))
        elif metered:
            hp=integer(symbol('AL_HP'),0,255,'AL_HP')
            current=integer(symbol('MAPVAR3'),0,0x1ffe,'MAPVAR3')
            maximum=integer(symbol('MAPVAR2'),0,0x1ffe,'MAPVAR2')
            export=integer(symbol('P_EXPORTB'),0,255,'P_EXPORTB')
            ret=integer(symbol('P_RETURN'),0,255,'P_RETURN')
            code.extend(bytes([export,hp])+current.to_bytes(2,'little'))
            code.extend(bytes([integer(symbol('P_SETB'),0,255,'P_SETB'),0xa7,scratch,
                               export,scratch])+(current+1).to_bytes(2,'little'))
            code.extend(bytes([integer(symbol('P_IFZEROB'),0,255,'P_IFZEROB'),hp])+(handler+23).to_bytes(2,'little'))
            code.extend(bytes([integer(symbol('P_SETB'),0,255,'P_SETB'),program['boss_meter'],scratch,
                               export,scratch])+maximum.to_bytes(2,'little')+bytes([ret]))
            # Zero HP clears the meter before emitting the death signal below.
            code.extend(bytes([export,hp])+maximum.to_bytes(2,'little'))
        code.extend(bytes([integer(symbol('P_SETB'),0,255,'P_SETB'),1,scratch,
                           integer(symbol('P_EXPORTB'),0,255,'P_EXPORTB'),scratch]))
        code.extend(marker.to_bytes(2,'little'))
        code.append(integer(symbol('P_RETURN'),0,255,'P_RETURN'))
    return base+start, bytes(code)

def patches(program, image, symbols):
    at, code = assemble(program,image,symbols)
    original = image[at:at+len(code)]
    result=[]
    i=0
    while i<len(code):
        if code[i]==original[i]:
            i+=1
            continue
        end=i+1
        while end<len(code) and code[end]!=original[end]:
            end+=1
        result.append({'offset':at+i, 'expected':original[i:end].hex(), 'replacement':code[i:end].hex()})
        i=end
    return result, (at,at+len(code))
