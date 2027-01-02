"""Editable author briefs. These are not runtime dialogue or gameplay rules."""
from project import require


def validate_brief(text):
    require(type(text) is str and 1<=len(text)<=1000 and bool(text.strip())
            and all(c.isprintable() or c in '\n\t' for c in text),
            'mission.brief','use 1..1000 characters of readable text')
    return text


def campaign_briefs(missions):
    """Original review text for the reviewed branching campaign recipe."""
    native={
        'stage': 'RELAY BREAK\nOpen a corridor through the forward blockade by defeating its commander. '
                 'Divide fire between the two pilots and watch for the boss phase change. '
                 'The opening outcome selects one of the two follow-up missions.',
        'return-flight': 'REINFORCEMENT RUN\nIntercept the reinforcements on the outer approach. '
                         'Defeat the commander to reopen the route to the final relay. '
                         'Keep both pilots firing through the phase transition.',
        'city-return': 'CITY CIRCUIT\nReturn through the city corridor and break the renewed blockade. '
                       'Defeat the commander together to reach the final relay. '
                       'Treat this as a second combat visit, with a fresh boss encounter.',
        'finale': 'LAST RELAY\nDefeat the final commander and complete the route. '
                  'Both pilots should contribute through each boss phase; a clear ends the campaign.'}
    result={}
    for mission in missions:
        text=native[mission['id']]
        if mission.get('kind')=='arena-sentry':
            text='LAST RELAY\nDestroy the sentry to complete the route. Both pilots share the arena but aim independently. '
            text+='Use flight or walker movement, read attack windups, and concentrate fire when the boss is vulnerable. '
            text+='Review the selected phase program and any shield parts before tuning the encounter.'
        result[mission['id']]=validate_brief(text)
    return result


def validate_player_briefing(text):
    require(type(text) is str and 1<=len(text)<=320 and bool(text.strip())
            and all(32<=ord(c)<=126 or c=='\n' for c in text),
            'mission.briefing','use 1..320 printable ASCII characters or newlines')
    return text
