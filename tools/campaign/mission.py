"""Compile bounded native encounters with checked continuations and outcomes."""
from project import require, obj, array, ident, integer, SYMBOL
from native import offset

COMMON='id op x y z delay shape'
# Read-only byte conditions. Equality matches both native and host semantics.
BRANCH_FIELDS={'players':'NUMPLAYERS','player-one-lives':'LIVES','player-two-lives':'LIVESTWO',
               'falco-health':'COCK','peppy-health':'BUNNY','slippy-health':'FROG',
               'player-one-buttons':'CONT0','player-two-buttons':'CONT1'}

def validate(program):
    obj(program,'format_version id mission target resume_record commands','map program')
    require(type(program['format_version']) is int and program['format_version']==1,
            'map program','unsupported version')
    for key in ('id','mission','resume_record'):
        ident(program[key], 'map program.'+key)
    require(type(program['target']) is str and SYMBOL.fullmatch(program['target']),
            program['id'],'invalid target map symbol')
    array(program['commands'],program['id'],512)
    require(program['commands'],program['id'],'empty encounter program')
    ids=set()
    bosses={}
    completed=set()
    components=[]
    for index,command in enumerate(program['commands']):
        require(type(command) is dict and command.get('op') in ('spawn-pickup','spawn-native','spawn-path','spawn-path-boss','spawn-boss-component','wait-boss-components','wait-distance','wait-native-boss','wait-path-boss','say','branch-byte','finish-branch'),
                program['id'],'unsupported encounter operation')
        op=command['op']
        keys=('id op x y z delay kind' if op=='spawn-pickup' else 'id op left right' if op=='wait-boss-components' else 'id op field equals then_exit else_exit' if op=='finish-branch' else 'id op field equals then_record' if op=='branch-byte' else 'id op dialogue channel' if op=='say' else 'id op boss' if op in ('wait-native-boss','wait-path-boss') else 'id op distance' if op=='wait-distance'
              else COMMON+(' strategy' if op=='spawn-native' else ' path health damage slot' if op=='spawn-boss-component' else ' path health damage'))
        obj(command,keys,program['id'])
        ident(command['id'],program['id']+'.actor/step')
        require(command['id'] not in ids,program['id'],'duplicate actor/step ID')
        ids.add(command['id'])
        if op=='spawn-boss-component':
            integer(command['slot'],0,1,command['id']+'.slot')
            require(command['delay']==0,command['id'],'component pair must spawn without a delay')
            if command['slot']==0:
                require(not components and len(bosses)==len(completed),command['id'],'component groups must be sequential')
                require(index+1<len(program['commands']) and program['commands'][index+1].get('op')=='spawn-boss-component'
                        and program['commands'][index+1].get('slot')==1,command['id'],'slot 1 must immediately follow slot 0')
            else:
                require(len(components)==1 and index>0 and program['commands'][index-1]['id']==components[0],
                        command['id'],'slot 1 must immediately follow slot 0')
            components.append(command['id']);bosses[command['id']]=command
        if op=='wait-boss-components':
            for key in ('left','right'):ident(command[key],command['id']+'.'+key)
            require(components==[command['left'],command['right']],command['id'],'objective must match pending component slots 0 and 1')
            completed.update(components);components=[]
            continue
        if op in ('branch-byte','finish-branch'):
            require(index==len(program['commands'])-1,command['id'],'branch must be the final encounter command')
            require(type(command['field']) is str and command['field'] in BRANCH_FIELDS,command['id'],'unsupported branch field')
            integer(command['equals'],0,255,command['id']+'.equals')
            if op=='branch-byte':
                ident(command['then_record'],command['id']+'.then_record')
            else:
                require(set(bosses)==completed,command['id'],'finish cannot bypass an unresolved native boss objective')
                for key in ('then_exit','else_exit'):
                    integer(command[key],11,16,command['id']+'.'+key)
                require(command['then_exit']!=command['else_exit'],command['id'],'branch outcomes must differ')
            continue
        if op=='say':
            ident(command['dialogue'],command['id']+'.dialogue')
            integer(command['channel'],1,2,command['id']+'.channel')
            continue
        if op in ('wait-native-boss','wait-path-boss'):
            ident(command['boss'],command['id']+'.boss')
            require(command['boss'] in bosses,command['id'],'objective must follow a supported native boss spawn')
            require(bosses[command['boss']]['op']==('spawn-path-boss' if op=='wait-path-boss' else 'spawn-native'),
                    command['id'],'objective type must match its boss spawn')
            require(command['boss'] not in completed,command['id'],'boss completion is consumed only once')
            require(len(bosses)-len(completed)==1,command['id'],'native boss objectives must be sequential')
            completed.add(command['boss'])
            continue
        if op=='spawn-native' and command['strategy']=='BOSS7_ISTRAT':
            require(not components,command['id'],'native boss cannot overlap a component group')
            bosses[command['id']]=command
        if op=='spawn-path-boss':
            require(len(bosses)==len(completed),command['id'],'authored boss objectives must be sequential')
            bosses[command['id']]=command
        if op=='wait-distance':
            integer(command['distance'],1,32767,command['id']+'.distance')
            continue
        for axis in ('x','y','z'):
            integer(command[axis],-32768,32767,command['id']+'.'+axis)
        integer(command['delay'],0,32767,command['id']+'.delay')
        if op=='spawn-pickup':
            from supplies import KINDS
            require(command['kind'] in KINDS,command['id'],'unsupported pickup kind; choose '+', '.join(KINDS))
            continue
        for name in ('shape', 'strategy' if op=='spawn-native' else 'path'):
            require(type(command[name]) is str and SYMBOL.fullmatch(command[name]), command['id'],
                    'invalid '+name+' symbol')
        if op in ('spawn-path','spawn-path-boss','spawn-boss-component'):
            require(command['path'].startswith('PATH_'),command['id'],'path must name an exported PATH_ entry')
            integer(command['health'],1,255 if op=='spawn-path' else 127,command['id']+'.health')
            integer(command['damage'],0,255,command['id']+'.damage')
    require(all(actor in completed for actor,spawn in bosses.items() if spawn['op'] in ('spawn-path-boss','spawn-boss-component')),
            program['id'],'authored bosses must complete their objective before native continuation')
    return program

def assemble(program, project, image, symbols, *, wait_markers=None):
    validate(program)
    def symbol(name, predicate=lambda v:True):
        values={v for v in symbols.get(name,[]) if predicate(v)}
        require(len(values)==1,name,'missing or ambiguous native binding')
        return values.pop()
    missions={m['id']:m for m in project['missions']}
    require(program['mission'] in missions,program['id'],'unknown mission')
    records={r['id']:r for r in missions[program['mission']]['records']}
    branch_records={}
    for m in project['missions']:
        for record in m['records']:
            branch_records.setdefault(record['id'],[]).append(record)
    require(program['resume_record'] in records,program['id'],'unknown continuation record')
    resume=records[program['resume_record']]
    require(resume['id']==f"record-{resume['offset']:06x}",program['id'],'continuation must be an imported native map record')
    start=offset(symbol(program['target']),len(image))
    end=resume['offset']
    require(start<end and start//0x8000==end//0x8000,program['id'],
            'continuation must follow the target in the same native map bank')
    shapes_at=offset(symbol('SHAPES'),len(image))
    strategies_at=offset(symbol('ISTRATS'),len(image))
    require(shapes_at+512<=len(image) and strategies_at+1024<=len(image),'map program','truncated native tables')
    shapes={int.from_bytes(image[shapes_at+i*2:shapes_at+i*2+2],'little') for i in range(256)}
    strategies={int.from_bytes(image[strategies_at+i*4:strategies_at+i*4+3],'little') for i in range(256)}
    code=bytearray()
    compiled_waits={}
    component_pack=any('boss_component' in p for p in project.get('programs',[]))
    def emit(value,width=1,signed=False):
        integer(value,-(1<<(width*8-1)) if signed else 0,(1<<(width*8-int(signed)))-1,'native operand')
        code.extend(value.to_bytes(width,'little',signed=signed))
    def map_pointer(at):
        return ((at//0x8000)<<16)|(at%0x8000)
    for command in program['commands']:
        if command['op']=='spawn-pickup':
            from supplies import require_adapter, BINDINGS
            require_adapter(project.get('required_mechanics',[]),command['kind'],command['id'])
            if command['kind']=='none':
                if command['delay']:
                    emit(18);emit(command['delay'],2)
                continue
            # Lower the reviewed type to native bindings without changing the
            # source command or allowing model/strategy mismatches. A disabled
            # supply retains its stable ID and travel delay in the project.
            shape,strategy=BINDINGS[command['kind']]
            command={key:value for key,value in command.items() if key!='kind'}
            command.update(op='spawn-native',shape=shape,strategy=strategy)
        if command['op']=='wait-boss-components':
            marker=symbol('MAPVAR4')
            require(0<=marker<0x1fff,command['id'],'component signals must bind native low WRAM')
            at=start+len(code)
            for slot in range(2):
                emit(128);emit(marker+slot,3);emit(1);emit((at+14*(slot+1))%0x8000,2)
                emit(18);emit(1,2);emit(46);emit(map_pointer(at),3)
            continue
        if command['op']=='finish-branch':
            require('native-route' in project.get('required_mechanics',[]),command['id'],'finish requires native-route')
            exits=missions[program['mission']]['exits']
            require(all('native-'+str(command[key]) in exits for key in ('then_exit','else_exit')),
                    command['id'],'finish outcomes must have explicit mission exits')
            address=symbol(BRANCH_FIELDS[command['field']])
            finished=symbol('LEVELFINISHED')
            require(0<=address<0x2000 and 0<=finished<0x1fff,command['id'],'finish fields must bind native low WRAM')
            # False block is seven bytes. Both outcomes use the existing native
            # transition service; this command does not change actor health.
            at=start+len(code)
            emit(128);emit(address,3);emit(command['equals']);emit((at+14)%0x8000,2)
            for key in ('else_exit','then_exit'):
                emit(94);emit(command[key],2);emit(finished,3);emit(2)
            continue
        if command['op']=='branch-byte':
            require(command['then_record'] in branch_records,command['id'],'unknown branch continuation record')
            matches=branch_records[command['then_record']]
            require(len(matches)==1,command['id'],'ambiguous branch continuation record')
            target=matches[0]
            at=target['offset']
            require(target['id']==f"record-{at:06x}",command['id'],'branch continuation must be an imported native map record')
            require(end<=at<len(image) and at//0x8000==start//0x8000,command['id'],
                    'branch continuation must follow the authored prefix in the same native map bank')
            address=symbol(BRANCH_FIELDS[command['field']])
            require(0<=address<0x2000,command['id'],'branch field must bind native low WRAM')
            # Native mapjmpvareq compares one byte without signed-order ambiguity.
            emit(128);emit(address,3);emit(command['equals']);emit(at%0x8000,2)
            continue
        if command['op']=='say':
            lines={line['id']:line for line in project.get('dialogue',[])}
            require(command['dialogue'] in lines,command['id'],'unknown dialogue ID')
            line=lines[command['dialogue']]
            from dialogue import binding
            binding(line,image,symbols)
            emit((130 if line['table']=='MESSAGES' else 142) if command['channel']==1
                 else (144 if line['table']=='MESSAGES' else 146))
            emit(line['index'])
            continue
        if command['op']=='wait-native-boss':
            at=start+len(code)
            # CHKBOSSDEAD consumes the native completion flag. False mapif
            # yields before the following backward jump; true skips the loop.
            emit(44);emit(symbol('CHKBOSSDEAD'),3);emit((at+10)%0x8000,2)
            emit(46);emit(map_pointer(at),3)
            continue
        if command['op']=='wait-path-boss':
            marker=symbol('MAPVAR4')
            require(0<=marker<0x2000,command['id'],'boss signal must bind native low WRAM')
            at=start+len(code)
            emit(128);emit(marker,3);emit(1);emit((at+14)%0x8000,2)
            emit(18);emit(1,2)  # Yield map travel before checking again.
            emit(46);emit(map_pointer(at),3)
            continue
        if command['op']=='wait-distance':
            emit(18);emit(command['distance'],2)
            following=start+len(code)
            compiled_waits[command['id']]={
                'origin_cursor': ((following//0x8000)<<16)|0x8000|(following%0x8000),
                'origin_wait': command['distance']}
            continue
        shape=symbol(command['shape'],lambda v:0<=v<=65535)
        require(shape in shapes,command['id'],'shape is not in the supported native map table')
        strategy=symbol(command['strategy'] if command['op']=='spawn-native' else 'PATH_ISTRAT')
        require(strategy in strategies,command['id'],'strategy is not in the native initializer table')
        if command['op'] in ('spawn-path-boss','spawn-boss-component'):
            paths=[p for p in project.get('programs',[]) if p['target']==command['path']]
            require(len(paths)==1 and paths[0].get('defeat_signal') is True,command['id'],
                    'authored boss requires a unique path program with defeat_signal')
            require(command['health']<=paths[0].get('boss_meter',127),command['id'],
                    'spawn health exceeds boss meter maximum')
            require((paths[0].get('boss_component')==command['slot']) if command['op']=='spawn-boss-component'
                    else 'boss_component' not in paths[0],command['id'],'component path must match its spawn type and slot')
            marker=symbol('MAPVAR4')
            require(0<=marker<0x2000,command['id'],'boss signal must bind native low WRAM')
            if component_pack and (command['op']=='spawn-path-boss' or command['slot']==0):
                for name in ('MAPVAR2','MAPVAR3','MAPVAR4'):
                    address=symbol(name);require(0<=address<0x1fff,command['id'],'component state must bind native low WRAM')
                    emit(94);emit(0,2);emit(address,3)
                control=symbol('MAPVAR1');require(0<=control<0x1fff,command['id'],'component control must bind native low WRAM')
                emit(94);emit(0xc02b if command['op']=='spawn-boss-component' else 0x5101,2);emit(control,3)
            elif not component_pack:
                emit(92);emit(0);emit(marker,3)
        # Zero-delay spawn ensures all path/health operands are installed before
        # the native strategy runs; the requested delay follows initialization.
        emit(134);emit(0,2)
        for axis in ('x','y','z'):
            emit(command[axis],2,True)
        emit(shape,2);emit(strategy,3)
        if command['op'] in ('spawn-path','spawn-path-boss','spawn-boss-component'):
            path=symbol(command['path'])
            integer(path,0,65535,command['id']+'.path')
            emit(140);emit(path,2)
            for field,binding in [('health','AL_HP'),('damage','AL_AP')]:
                emit(54);emit(symbol(binding),2);emit(command[field])
        if command['delay']:
            emit(18);emit(command['delay'],2)
    # Native mapgoto stores a bank-relative 15-bit offset (no 0x8000 bit).
    # A full CPU address is accepted by the host inspector but not WORLD.ASM.
    # Continuing at an existing checked record retains authored boss/outro
    # behavior. Explicit finish-branch outcomes end above without this continuation.
    if program['commands'][-1]['op']!='finish-branch':
        emit(46);emit(((end//0x8000)<<16)|(end%0x8000),3)
    require(len(code)<=end-start,program['id'],f'encounter needs {len(code)} bytes; available prefix is {end-start}')
    if wait_markers is not None:
        # Publish metadata only after every command and allocation check passed.
        wait_markers.update(compiled_waits)
    return start,bytes(code)

def patches(program,project,image,symbols):
    start,code=assemble(program,project,image,symbols)
    source=image[start:start+len(code)]
    result=[];i=0
    while i<len(code):
        if source[i]==code[i]:
            i+=1;continue
        end=i+1
        while end<len(code) and source[end]!=code[end]:
            end+=1
        result.append({'offset':start+i,'expected':source[i:end].hex(),'replacement':code[i:end].hex()})
        i=end
    return result,(start,start+len(code))
