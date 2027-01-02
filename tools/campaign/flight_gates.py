"""Checked authoring contract for native rail gate origins.

Not yet an accepted project field or a pack extension. Keep descriptors explicit
until the runtime consumes them; existing compilers must not silently drop them.
"""
from project import obj, array, ident, integer, require


def validate(plan):
    require(type(plan) is dict, 'flight gates', 'expected object')
    origins = 'origin_record' if 'origin_record' in plan else 'origin_program origin_command'
    obj(plan, 'format_version maximum_step gates ' + origins, 'flight gates')
    integer(plan['format_version'], 1, 1, 'flight gates.version')
    for key in origins.split():
        ident(plan[key], 'flight gates.' + key)
    integer(plan['maximum_step'], 1, 32767, 'flight gates.maximum_step')
    array(plan['gates'], 'flight gates.gates', 64)
    require(plan['gates'], 'flight gates', 'expected at least one gate')
    previous = 0
    for index, gate in enumerate(plan['gates']):
        where = f'flight gates[{index}]'
        obj(gate, 'distance x y half_width half_height', where)
        integer(gate['distance'], previous + 1, 1 << 24, where + '.distance')
        previous = gate['distance']
        for axis in ('x', 'y'):
            integer(gate[axis], -32768, 32768, where + '.' + axis)
        for axis in ('half_width', 'half_height'):
            integer(gate[axis], 1, 32768, where + '.' + axis)
    return plan


def bind(plan, mission, image, *, patches=(), owned_spans=()):
    """Bind an imported, unchanged wait record to its post-dispatch CPU cursor.

    The caller supplies all compiled patch spans and authored-program ownership
    spans, including programs whose replacement bytes happen to equal the base.
    The resulting descriptor is for the upcoming runtime/pack adapter.
    """
    validate(plan)
    require('origin_record' in plan, 'flight gates.origin', 'use bind_authored for a program origin')
    require(mission.get('kind', 'native') == 'native', 'flight gates', 'native mission required')
    matches = [r for r in mission['records'] if r['id'] == plan['origin_record']]
    require(len(matches) == 1, 'flight gates.origin', 'missing or ambiguous origin record')
    record = matches[0]
    start = integer(record['offset'], 0, len(image) - 1, 'flight gates.origin.offset')
    require(record['id'] == f'record-{start:06x}', 'flight gates.origin', 'expected imported record identity')
    end = start + 3
    require(end < len(image) and start // 0x8000 == end // 0x8000,
            'flight gates.origin', 'origin and following cursor must remain in one ROM bank')
    from project import hexbytes
    source = hexbytes(record['source'], 'flight gates.origin.source')
    require(len(source) == 3 and source[0] == 18 and image[start:end] == source,
            'flight gates.origin', 'expected unchanged native wait-distance record')
    wait = int.from_bytes(source[1:], 'little', signed=True)
    # Strictly greater: native dispatch can arrive with one step of overshoot.
    require(wait > plan['maximum_step'], 'flight gates.origin',
            'wait must exceed maximum source step to remain observable')
    for patch in patches:
        size = len(hexbytes(patch['expected'], 'flight gates.patch'))
        require(not (patch['offset'] < end and start < patch['offset'] + size),
                'flight gates.origin', 'origin overlaps a compiled edit')
    for begin, limit in owned_spans:
        require(not (begin < end and start < limit), 'flight gates.origin',
                'origin is owned by an authored program')
    # Imported editable fields are also checked, even when patches were omitted.
    for field in record['fields']:
        offset, width = field['offset'], field['width']
        require(0 <= offset and 0 < width and offset + width <= 3,
                'flight gates.origin', 'invalid origin field span')
        expected = int.from_bytes(source[offset:offset + width], 'little', signed=field['signed']) * field['scale']
        require(field['value'] == expected, 'flight gates.origin', 'origin field was edited')
    return {'format_version': 1, 'origin_cursor': ((end // 0x8000) << 16) | 0x8000 | (end % 0x8000),
            'origin_wait': wait, 'maximum_step': plan['maximum_step'], 'gates': [dict(g) for g in plan['gates']]}


def bind_authored(plan, mission, project, image, symbols):
    """Resolve a named wait from the same assembler that emits its instructions.

    Full pack compilation must still perform its ordinary patch ownership checks.
    No native address supplied by a user is trusted or inferred from a source tick.
    """
    validate(plan)
    require('origin_program' in plan, 'flight gates.origin', 'expected program origin')
    require(mission.get('kind', 'native') == 'native', 'flight gates', 'native mission required')
    matches = [p for p in project.get('map_programs', []) if p['id'] == plan['origin_program']]
    require(len(matches) == 1, 'flight gates.origin', 'missing or ambiguous origin program')
    program = matches[0]
    require(program['mission'] == mission['id'], 'flight gates.origin', 'origin belongs to another mission')
    from mission import assemble
    markers = {}
    assemble(program, project, image, symbols, wait_markers=markers)
    require(plan['origin_command'] in markers, 'flight gates.origin', 'origin must name an explicit wait-distance command')
    marker = markers[plan['origin_command']]
    require(marker['origin_wait'] > plan['maximum_step'], 'flight gates.origin',
            'wait must exceed maximum source step to remain observable')
    return {'format_version': 1, **marker, 'maximum_step': plan['maximum_step'],
            'gates': [dict(g) for g in plan['gates']]}
