"""Bounded prefix inspection for interception validation tools."""


def prefix_size(data):
    if len(data)<8 or data[:7]!=b'SFEINT0' or data[7] not in b'1234':
        raise ValueError('Unknown interception envelope')
    end=8 if data[7]==ord('1') else 10
    if data[7]==ord('4'):
        end+=1  # targeting rule
        for _ in range(4):
            if end>=len(data) or not 1<=data[end]<=12:raise ValueError('Invalid crew name length')
            end+=1+data[end]
        end+=2  # reserve classes
    if end>len(data):raise ValueError('Truncated interception prefix')
    return end
