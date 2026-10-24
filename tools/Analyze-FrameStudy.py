"""Analyze buffered, real-player traces; standard library only, no guessed metrics."""
import csv, json, math, statistics, pathlib, argparse, collections

def percentile(values, p):
    a = sorted(values)
    if not a: return 0
    x = (len(a)-1)*p; i = int(x); f = x-i
    return a[i]*(1-f)+a[min(i+1,len(a)-1)]*f

def stats(a):
    if not a: return {}
    return dict(mean=statistics.mean(a),p95=percentile(a,.95),p99=percentile(a,.99),
                p999=percentile(a,.999),stdev=statistics.pstdev(a),maximum=max(a))

def correlation(a,b):
    if not a or statistics.pstdev(a)==0 or statistics.pstdev(b)==0: return None
    ma,mb=statistics.mean(a),statistics.mean(b)
    return sum((x-ma)*(y-mb) for x,y in zip(a,b))/math.sqrt(sum((x-ma)**2 for x in a)*sum((x-mb)**2 for x in b))

def analyze(path):
    manifest=json.loads(path.with_suffix('.manifest.json').read_text(encoding='utf-8-sig'))
    rows=[{k:float(v) for k,v in r.items()} for r in csv.DictReader(path.open())]
    rows=[r for r in rows if manifest['analyzeStart']<=r['playhead_s']<=manifest['analyzeEnd'] and r['interval_ms']>0]
    intervals=[r['interval_ms'] for r in rows]; durations=[r['frame_ms'] for r in rows]
    result=dict(label=manifest['label'],case=manifest['case'],repeat=manifest['repeat'],sourceCommit=manifest['sourceCommit'],
                frames=len(rows),interval_ms=stats(intervals),processing_ms=stats(durations))
    result['fps']=1000/statistics.mean(intervals)
    result['low1_fps']=1000/statistics.mean(sorted(intervals,reverse=True)[:max(1,math.ceil(len(rows)*.01))])
    scopes=[k for k in rows[0] if k.endswith('_ms') and k not in ('interval_ms','frame_ms')]
    result['scopes']={k:stats([r[k] for r in rows]) for k in scopes}
    result['associations']={}
    for k in ('key_down','key_up','judgements','text_misses','cpp_allocations','visible_notes','bga_rebuilt'):
        yes=[r['interval_ms'] for r in rows if r[k]>0]; no=[r['interval_ms'] for r in rows if r[k]==0]
        result['associations'][k]=dict(pearson_interval=correlation(intervals,[r[k] for r in rows]),
            pearson_processing=correlation(durations,[r[k] for r in rows]),positive_count=len(yes),positive=stats(yes),zero=stats(no))
    result['spikes']={}
    for name,threshold in [('over_2ms',2),('over_twice_median',2*statistics.median(intervals))]:
        spikes=[r for r in rows if r['interval_ms']>threshold]; clusters=[]
        for r in rows:
            if r['interval_ms']>threshold:
                if not clusters or not clusters[-1]['open']: clusters.append(dict(open=True,frames=0,duration_ms=0,start=r['wall_s']))
                clusters[-1]['frames']+=1;clusters[-1]['duration_ms']+=r['interval_ms']
            elif clusters: clusters[-1]['open']=False
        deltas=[1000*(b['wall_s']-a['wall_s']) for a,b in zip(spikes,spikes[1:])]
        result['spikes'][name]=dict(threshold_ms=threshold,frames=len(spikes),clusters=len(clusters),
            total_duration_ms=sum(r['interval_ms'] for r in spikes),max_cluster_ms=max([c['duration_ms'] for c in clusters] or [0]),
            interarrival_ms=stats(deltas),phase24_counts=dict(collections.Counter(int(r['wall_s']*1000)%24 for r in spikes)))
    events=list(csv.DictReader(pathlib.Path(str(path)+'.events.csv').open()))
    intended=collections.defaultdict(collections.deque); delays=[]; actual=0
    for e in events:
        kind=int(e['kind']); lane=int(e['value'])
        if kind in (10,11): intended[(kind-9,lane)].append(float(e['chart_s']))
        elif kind in (1,2):
            actual+=1
            if intended[(kind,lane)]: delays.append(1000*(float(e['chart_s'])-intended[(kind,lane)].popleft()))
    result['software_dispatch_ms']=stats(delays)
    result['events']=dict(actual=actual,unmatched=sum(map(len,intended.values())),matched=len(delays))
    result['run_log']=path.with_suffix('.log').read_text(encoding='utf-8-sig',errors='replace')
    return result

if __name__=='__main__':
    p=argparse.ArgumentParser();p.add_argument('directory');p.add_argument('--output',default='summary.json');args=p.parse_args()
    results=[analyze(x) for x in sorted(pathlib.Path(args.directory).glob('*.csv')) if not x.name.endswith('.events.csv')]
    pathlib.Path(args.output).write_text(json.dumps(results,indent=2,ensure_ascii=False),encoding='utf8')
    for r in results:
        s=r['interval_ms'];print(f"{r['label']:10} {r['case']:22} r{r['repeat']} FPS {r['fps']:7.1f} low {r['low1_fps']:6.1f} P99 {s['p99']:6.3f} P999 {s['p999']:6.3f} std {s['stdev']:5.3f}")
        top=sorted(r['scopes'].items(),key=lambda kv:kv[1]['p99'],reverse=True)[:6]
        print('  '+', '.join(f'{k} p99={v["p99"]:.3f}' for k,v in top))
