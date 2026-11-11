#!/usr/bin/env python3
"""Exercise lighting on the public Wokwi profile only; never a real installation."""
import argparse
import copy
import json
import time
import urllib.request
import urllib.error
from http.cookiejar import CookieJar


def main():
    parser=argparse.ArgumentParser(description=__doc__)
    parser.add_argument('--url',default='http://127.0.0.1:8180')
    args=parser.parse_args()
    base=args.url.rstrip('/')
    opener=urllib.request.build_opener(urllib.request.HTTPCookieProcessor(CookieJar()))
    csrf=''
    def request(path,method='GET',data=None,token=None):
        headers={'Content-Type':'application/json'}
        if token is not None:headers['X-CSRF-Token']=token
        req=urllib.request.Request(base+path,method=method,headers=headers,data=None if data is None else json.dumps(data).encode())
        try:
            with opener.open(req,timeout=20) as r:return r.status,json.loads(r.read())
        except urllib.error.HTTPError as e:e.read();return e.code,None
    code,_=request('/api/lights');assert code==401
    code,auth=request('/api/login','POST',{'password':'wokwi-test-only'});assert code==200
    csrf=auth['csrf']
    code,settings=request('/api/settings');assert code==200 and settings['simulation_build'],'Refusing mutations outside Wokwi'
    code,original=request('/api/lights');assert code==200 and len(original['channels'])==18
    assert len(set(original['allowed_pins']))==18 and 14 not in original['allowed_pins'] and 13 not in original['allowed_pins']
    code,_=request('/api/lights','PUT',original);assert code==401
    try:
        for mutate in [lambda c:c['channels'][0].update(pin=14),
                       lambda c:c['channels'][0].update(pin=c['channels'][1]['pin']),
                       lambda c:c.update(end_minute=c['start_minute']),
                       lambda c:c['channels'][0].update(brightness=101)]:
            bad=copy.deepcopy(original);mutate(bad)
            code,_=request('/api/lights','PUT',bad,csrf);assert code==400
        print('PASS: authentication, CSRF, 18 allowed pins and rejected invalid configs',flush=True)
        test=copy.deepcopy(original);test['enabled']=False
        for light in test['channels']:
            light.update(enabled=True,effect='steady',brightness=100,min_brightness=0,fade_in_s=0,fade_out_s=0,delay_s=0,early_off_s=0)
        code,saved=request('/api/lights','PUT',test,csrf);assert code==200 and len(saved['channels'])==18
        code,status=request('/api/status');assert code==200 and not status['running'] and not any(c['brightness'] for c in status['lighting']['channels'])
        code,_=request('/api/lights/preview','POST',{'channel_id':18,'duration_s':10},csrf);assert code==400
        code,_=request('/api/lights/preview','POST',{'channel_id':-1,'duration_s':3},csrf);assert code==200
        time.sleep(.3)
        code,status=request('/api/status');assert code==200 and all(c['brightness']==100 for c in status['lighting']['channels']) and not status['running']
        time.sleep(3.2)
        code,status=request('/api/status');assert code==200 and status['lighting']['preview_remaining_s']==0 and not any(c['brightness'] for c in status['lighting']['channels'])
        # Exercise real 50% PWM on every output (capturable by Wokwi analyzers).
        for light in test['channels']:light['brightness']=50
        code,_=request('/api/lights','PUT',test,csrf);assert code==200
        code,_=request('/api/lights/preview','POST',{'channel_id':-1,'duration_s':3},csrf);assert code==200
        time.sleep(.3)
        code,status=request('/api/status');assert code==200 and all(c['brightness']==50 for c in status['lighting']['channels'])
        time.sleep(3.2)
        code,status=request('/api/status');assert code==200 and not any(c['brightness'] for c in status['lighting']['channels'])
        for light in test['channels']:light['brightness']=100
        # Single channel preview also works when the channel and global switch are disabled.
        test['channels'][0]['enabled']=False
        code,_=request('/api/lights','PUT',test,csrf);assert code==200
        code,_=request('/api/lights/preview','POST',{'channel_id':0,'duration_s':10},csrf);assert code==200
        time.sleep(.2)
        code,status=request('/api/status');assert code==200
        assert [c['brightness'] for c in status['lighting']['channels']]==[100]+[0]*17
        code,_=request('/api/lights/preview/stop','POST',{},csrf);assert code==200
        code,status=request('/api/status');assert code==200 and not any(c['brightness'] for c in status['lighting']['channels'])
        print('PASS: 18-channel preview, timed expiry, disabled-channel preview, cancel and relay isolation',flush=True)
    finally:
        request('/api/lights/preview/stop','POST',{},csrf)
        code,_=request('/api/lights','PUT',original,csrf);assert code==200
        request('/api/logout','POST',{},csrf)
    print('PASS: original lighting configuration restored',flush=True)

if __name__=='__main__':main()
