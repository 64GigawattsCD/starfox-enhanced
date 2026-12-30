"""Opt-in, pinned EX pickup repairs; no resource or collision emulation."""
from project import require

MECHANIC = 'ex-bomb-collector'
MANIFEST = 4133128257
CRC32 = 3852125214
# ITEM5_STRAT's non-multitap P2 lookup, before the unchanged distance checks.
START = 0x13be5c
EXPECTED = bytes.fromhex(
    'c220ad2a158db917e220c220a9c4b32247ea0fc00000e220d0045c7ac013'
    'c220a9c0cb2247ea0fc00000e220d0045c7ac013')

# Separate capabilities retain the existing bomb pack bytes and let authors
# request only the reviewed pickup routines. Wireframe also repairs the same
# consecutive lookup in its P2 model-change block.
UPGRADES = {
    'ex-laser-collector': ('ITEM7_STRAT',0x13cc20,((0x13cc92,0x13ced9),)),
    'ex-wireframe-collector': ('ITEM6_STRAT',0x13c092,
                             ((0x13c102,0x13c2c1),(0x13c26c,0x13c2aa))),
}

PLAYER_MECHANIC='ex-player-pickups'

def player_patches(project,image,symbols):
    """Find the actual active P2 object, independent of its selected ship model."""
    # Reuse every old-site guard before replacing any bytes. The wire model
    # update uses the same identity check as the three collection routines.
    result=[patches(project,image,symbols)]
    for mechanic in UPGRADES:result.extend(upgrade_patches(project,image,symbols,mechanic))
    for name,value in {'PLAYPTTWO':0x1d0d,'ALLST':0x152a,'_NEXT':0,
                       'AL_STRATPTR':22,'TWOPLAYER_STRAT':0x13e516}.items():
        require(set(symbols.get(name,[]))=={value},PLAYER_MECHANIC,f'unexpected {name} binding')
    for authored,span in result:
        for patch in authored:
            # A16/I16 entry. Preserve X (the pickup), walk the active list,
            # compare each pointer to PLAYPTTWO, then require the full 24-bit
            # player strategy. A retired/reused slot with another strategy is
            # not P2. Successful Y is the native object pointer; A exits at 8
            # bits. Failure restores X, clears Y and uses the original jump.
            # 00 REP #$20; PHX; LDX ALLST
            # 06 BEQ fail; CPX PLAYPTTWO; BEQ found
            # 13 LDA _NEXT,X; TAX; BRA 06
            # 19 found: LDA AL_STRATPTR,X; CMP #$e516; BNE fail
            # 27 SEP #$20; LDA AL_STRATPTR+2,X; CMP #$13; BNE fail
            # 36 TXY; PLX; BRA end
            # 40 fail: PLX; SEP #$20; LDY #0; JML original failure
            # 50 end: original native distance/model instructions
            expected=bytes.fromhex(patch['expected'])
            code=bytes.fromhex('c220daae2a15f020ec0d1df006bd0000aa80f3'
                'bd1600c916e5d00de220bd1800c913d0049bfa800a'
                'fae220a000005c')+expected[-3:]
            require(len(code)==len(expected)==50,PLAYER_MECHANIC,'internal identity lookup size mismatch')
            patch['replacement']=code.hex()
    return result

def upgrade_patches(project,image,symbols,mechanic):
    require(mechanic in UPGRADES,mechanic,'unknown pickup adapter')
    base=project['base']
    require(base['experience']=='ex' and base['manifest']==MANIFEST and base['crc32']==CRC32,
            mechanic,'unsupported EX layout; review the collector before porting this adapter')
    require(symbols is not None,mechanic,'native symbols are required')
    name,strategy,sites=UPGRADES[mechanic]
    for key,value in {name:strategy,'FIND_OBJECT_L':0x0fea47,'ALLST':0x152a,'FOBJ':0x17b9}.items():
        require(set(symbols.get(key,[]))=={value},mechanic,f'unexpected {key} binding')
    for key,value in {'PLAYERTWO1':0xb3c4,'PLAYER2SHPARWING':0xcbc0}.items():
        require(value in symbols.get(key,[]),mechanic,f'missing {key} shape binding')
    from native import offset
    result=[]
    for start,failure in sites:
        tail=bytes.fromhex('e220d0045c')+failure.to_bytes(3,'little')
        expected=(bytes.fromhex('c220ad2a158db917e220c220a9c4b32247ea0fc00000')+tail
                  +bytes.fromhex('c220a9c0cb2247ea0fc00000')+tail)
        replacement=(bytes.fromhex('c220ad2a158db917a9c4b32247ea0fc00000d016'
            'ad2a158db917a9c0cb2247ea0fc00000eaeaeaeaeaea')+tail)
        at=offset(start,len(image))
        require(image[at:at+len(expected)]==expected,mechanic,'collector instructions differ from reviewed source')
        require(len(replacement)==len(expected)==50,mechanic,'internal repair size mismatch')
        result.append(([dict(offset=at,expected=expected.hex(),replacement=replacement.hex())],(at,at+len(expected))))
    return result

def patches(project, image, symbols):
    base = project['base']
    require(base['experience']=='ex' and base['manifest']==MANIFEST and base['crc32']==CRC32,
            MECHANIC, 'unsupported EX layout; review the collector before porting this adapter')
    require(symbols is not None, MECHANIC, 'native symbols are required')
    for name,value in {'ITEM5_STRAT':0x13bdfb, 'FIND_OBJECT_L':0x0fea47,
                       'ALLST':0x152a, 'FOBJ':0x17b9}.items():
        require(set(symbols.get(name,[]))=={value}, MECHANIC, f'unexpected {name} binding')
    for name,value in {'PLAYERTWO1':0xb3c4,'PLAYER2SHPARWING':0xcbc0}.items():
        require(value in symbols.get(name,[]), MECHANIC, f'missing {name} shape binding')
    from native import offset
    at = offset(START,len(image))
    require(image[at:at+len(EXPECTED)]==EXPECTED, MECHANIC, 'collector instructions differ from reviewed source')
    # A16: reset search; try the normal ship. On success, skip the second
    # lookup. On failure, restart at the list head and try the alternate ship.
    # Both joins restore A8. Y remains the native found-object pointer; the
    # existing distance, reward/cap, sound and flash routines do all the work.
    replacement = bytes.fromhex(
        'c220ad2a158db917a9c4b32247ea0fc00000d016'
        'ad2a158db917a9c0cb2247ea0fc00000'
        'eaeaeaeaeaea'
        'e220d0045c7ac013')
    require(len(replacement)==len(EXPECTED),MECHANIC,'internal repair size mismatch')
    return [{'offset':at,'expected':EXPECTED.hex(),'replacement':replacement.hex()}], (at,at+len(EXPECTED))
