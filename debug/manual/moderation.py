#!/usr/bin/env python3
"""Read the local server review log and manage explicit bans. No network access."""
from argparse import ArgumentParser
from collections import Counter
from datetime import datetime, timezone
from pathlib import Path
import re
import time

def stamp(t):
    return datetime.fromtimestamp(t, timezone.utc).strftime('%Y-%m-%d %H:%M:%S UTC')

def main():
    parser = ArgumentParser(description=__doc__)
    parser.add_argument('--root', type=Path, default=Path.cwd(), help='game directory containing server_data and replays')
    parser.add_argument('--port', type=int, default=7777)
    sub = parser.add_subparsers(dest='command', required=True)
    sub.add_parser('list')
    show = sub.add_parser('show')
    show.add_argument('match', help='match stem from list')
    show.add_argument('--player', help='filter by ID or exact name')
    ban = sub.add_parser('ban')
    ban.add_argument('id')
    ban.add_argument('--reason', required=True)
    duration = ban.add_mutually_exclusive_group(required=True)
    duration.add_argument('--minutes', type=int)
    duration.add_argument('--permanent', action='store_true')
    unban = sub.add_parser('unban')
    unban.add_argument('id')
    sub.add_parser('bans')
    opt = parser.parse_args()
    directory = opt.root / 'server_data' / 'moderation' / str(opt.port)
    if not directory.is_dir():
        parser.error('No moderation data for this port. Enable moderation and start a match first.')
    files = sorted((p for p in directory.glob('*.tsv') if p.stem != 'bans' and p.is_file()),reverse=True)
    if opt.command in ('list','show'):
        if opt.command == 'show':
            files = [p for p in files if p.stem == opt.match]
            if not files: parser.error('Unknown match')
        for path in files:
            recording = opt.root / 'replays' / (path.stem + '.emr')
            print(path.stem, recording if recording.is_file() else '(no retained replay)')
            counts = Counter()
            with path.open(encoding='utf-8',errors='replace') as source:
                for line in source:
                    cells = line.rstrip('\n').split('\t')
                    if len(cells)!=8: continue
                    utc,ms,kind,by,name,target,who,text = cells
                    if not utc.isdecimal() or not ms.isdecimal(): continue
                    if kind in ('REPORT','DESCRIPTION'): counts[who,target]+=1
                    if opt.command != 'show' or opt.player and opt.player not in (by,name,target,who): continue
                    at = int(ms)//1000
                    flag = ' >>> ' if target else '     '
                    print(f'{flag}{stamp(int(utc)/1000)} {at//60:02}:{at%60:02} {kind:<11} {name} [{by}]', '→ '+who if target else '',text)
            for (who,key),count in counts.most_common(): print('    ',count,'reports / notes for',who,key)
        return
    path = directory / 'bans.tsv'
    bans = {}
    if path.exists():
        for line in path.read_text().splitlines():
            if not line.strip():continue
            columns=line.split('\t',2)
            if len(columns)!=3 or not columns[1].isdecimal():parser.error('Invalid bans.tsv entry. Correct it before editing.')
            bans[columns[0]]=(int(columns[1]),columns[2])
    if opt.command == 'bans':
        for key,(until,reason) in bans.items():
            print(key,stamp(until) if until else 'permanent',reason)
        return
    if not re.fullmatch('[a-f0-9]{32}',opt.id):parser.error('Use the 32-character ID from show')
    if opt.command=='ban':
        reason=' '.join(opt.reason.split())
        if not reason or len(reason.encode())>240:parser.error('Supply a reason of 1–240 bytes')
        if not opt.permanent and not 1<=opt.minutes<=52560000:parser.error('Choose a positive duration up to 100 years')
        bans[opt.id]=(0 if opt.permanent else int(time.time())+opt.minutes*60,reason)
    else:
        if opt.id not in bans:parser.error('No ban for this ID')
        del bans[opt.id]
    temp=path.with_suffix('.new')
    with temp.open('x',encoding='utf-8') as out:
        for key,(until,reason) in bans.items():print(key,until,reason,sep='\t',file=out)
    temp.replace(path)
    print('Updated',path,'for the next connection.')
if __name__=='__main__':main()
