#!/usr/bin/env python3
"""Test the actual simulated ESP HTTP API via the private Wokwi gateway.

Run only against the public simulation profile. No real bank calls are made.
"""
import argparse
from http.cookiejar import CookieJar
import json
import time
import urllib.error
import urllib.request


def main():
    parser = argparse.ArgumentParser(description=__doc__)
    parser.add_argument('--url', default='http://127.0.0.1:8180')
    parser.add_argument('--check-donation', action='store_true', help='Also inject a local mock donation and wait up to 80s')
    parser.add_argument('--mock-url', default='http://127.0.0.1:8081')
    args = parser.parse_args()
    base = args.url.rstrip('/')
    # Chrome shares localhost cookies across ports; other local apps can add
    # several KiB before our short session cookie. Exercise both parser and auth.
    extra_cookie = 'unrelated_local_app=' + 'x' * 3000
    header_probe = urllib.request.Request(base + '/', headers={'Cookie': extra_cookie})
    with urllib.request.urlopen(header_probe, timeout=20) as response:
        assert response.status == 200, 'Normal browser-sized headers must be accepted'
        response.read()
    cookies = CookieJar()
    opener = urllib.request.build_opener(urllib.request.HTTPCookieProcessor(cookies))

    def request(path, method='GET', data=None, csrf=None, authenticated=True):
        headers = {'Content-Type': 'application/json'}
        if csrf is not None:
            headers['X-CSRF-Token'] = csrf
        req = urllib.request.Request(base + path, method=method, headers=headers,
                                     data=None if data is None else json.dumps(data).encode())
        try:
            with (opener.open(req, timeout=20) if authenticated else urllib.request.urlopen(req, timeout=20)) as response:
                body = response.read().decode()
                try:
                    return response.status, json.loads(body)
                except json.JSONDecodeError:
                    return response.status, body
        except urllib.error.HTTPError as error:
            error.read()
            return error.code, None

    code, _ = request('/api/config', authenticated=False)
    assert code in (401, 403), 'Relay configuration must require authentication'
    code, auth = request('/api/auth')
    assert code == 200 and not auth['authenticated']
    code, login = request('/api/login', 'POST', {'password': 'wokwi-test-only'})
    assert code == 200 and login.get('csrf'), 'Simulation login failed'
    csrf = login['csrf']
    assert any(c.name == 'betlem_session' for c in cookies), 'Session cookie missing'
    session_cookie = next(c.value for c in cookies if c.name == 'betlem_session')
    auth_probe = urllib.request.Request(base + '/api/settings', headers={
        'Cookie': extra_cookie + '; betlem_session=' + session_cookie,
    })
    with urllib.request.urlopen(auth_probe, timeout=20) as response:
        assert response.status == 200, 'Session must work alongside unrelated cookies'
        response.read()
    code, settings = request('/api/settings')
    assert code == 200 and settings.get('simulation_build') is True, 'Refusing mutations outside the simulation profile'
    print('PASS: login required; simulation identity confirmed')

    for secret in ('wifi_password', 'ap_password', 'bank_token', 'admin_password', 'new_admin_password'):
        assert secret not in settings, 'A secret field was returned by GET settings'
    code, _ = request('/api/run', 'POST', {'duration_s': 1})
    assert code in (401, 403), 'Mutation without CSRF must fail'
    code, _ = request('/api/run', 'POST', {'duration_s': 1}, 'wrong-csrf')
    assert code in (401, 403), 'Mutation with wrong CSRF must fail'
    print('PASS: secret redaction and CSRF protection')

    code, original = request('/api/config')
    assert code == 200 and 'motors' not in original
    code, _ = request('/api/stop', 'POST', {}, csrf)
    assert code == 200
    test_config = dict(original, demo_enabled=False, manual_duration_s=2,
                       donation_duration_s=10, demo_interval_s=5, demo_duration_s=2)
    code, _ = request('/api/config', 'PUT', test_config, csrf)
    assert code == 200
    code, _ = request('/api/run', 'POST', {'duration_s': 0}, csrf)
    assert code == 400
    code, _ = request('/api/run', 'POST', {}, csrf)
    assert code == 200
    code, status = request('/api/status')
    assert code == 200 and status['running'] and status['source'] == 'manual'
    assert status['relay_pin'] == 14 and status['relay_active_level'] == 0
    assert not status['reserved_relay_on']
    code, _ = request('/api/config', 'PUT', test_config, csrf)
    assert code == 400, 'Configuration must not change while relay is on'

    def wait_status(predicate, timeout=15):
        deadline = time.monotonic() + timeout
        while time.monotonic() < deadline:
            code, current = request('/api/status')
            assert code == 200 and not current['reserved_relay_on']
            if predicate(current):
                return current
            time.sleep(0.2)
        raise AssertionError('Timed out waiting for relay state')

    wait_status(lambda s: not s['running'])
    code, _ = request('/api/stop', 'POST', {}, csrf)
    assert code == 200
    test_config['demo_enabled'] = True
    code, _ = request('/api/config', 'PUT', test_config, csrf)
    assert code == 200
    time.sleep(6)
    code, status = request('/api/status')
    assert code == 200 and not status['running'] and status['automation_paused']
    code, _ = request('/api/resume', 'POST', {}, csrf)
    assert code == 200
    wait_status(lambda s: s['running'] and s['source'] == 'schedule')
    wait_status(lambda s: not s['running'])
    code, _ = request('/api/stop', 'POST', {}, csrf)
    assert code == 200
    test_config['demo_enabled'] = False
    code, _ = request('/api/config', 'PUT', test_config, csrf)
    assert code == 200
    print('PASS: manual run, timed OFF, periodic demo, paused automation, GPIO13 reserved')

    # Force disabled bank mode before storing the disposable token: never call Fio.
    public_test_token = 'WokwiOnlyTestToken' + '0' * (64 - len('WokwiOnlyTestToken'))
    code, _ = request('/api/settings', 'PUT', {'bank_mode': 'disabled', 'bank_token': public_test_token}, csrf)
    assert code == 200
    code, after = request('/api/settings')
    assert code == 200 and after['bank_token_set'] and 'bank_token' not in after
    assert public_test_token not in json.dumps(after)
    code, _ = request('/api/settings', 'PUT', {'bank_token': ''}, csrf)
    assert code == 200
    code, after = request('/api/settings')
    assert code == 200 and after['bank_token_set'], 'Blank must keep the stored token'
    code, _ = request('/api/settings', 'PUT', {'clear_bank_token': True}, csrf)
    assert code == 200
    code, after = request('/api/settings')
    assert code == 200 and not after['bank_token_set']
    # Restore public mock mode, not production.
    restore = {'bank_mode': 'mock', 'mock_url': settings.get('mock_url', '')}
    code, _ = request('/api/settings', 'PUT', restore, csrf)
    assert code == 200
    print('PASS: write-only token, blank preservation, explicit clear')

    if args.check_donation:
        # Clear the deliberate Stop latch before testing the bank-driven run.
        code, _ = request('/api/run', 'POST', {'duration_s': 1}, csrf)
        assert code == 200
        donor_name = 'Wokwi E2E ' + str(time.time_ns())
        body = json.dumps({'amount': '50', 'name': donor_name, 'message': 'Local simulation test'}).encode()
        req = urllib.request.Request(args.mock_url.rstrip('/') + '/admin/transactions',
                                     data=body, headers={'Content-Type': 'application/json'}, method='POST')
        with urllib.request.urlopen(req, timeout=10) as response:
            assert response.status in (200, 201)
            response.read()
        deadline = time.monotonic() + 80
        while time.monotonic() < deadline:
            code, status = request('/api/status')
            if code == 200 and status.get('donor') == donor_name:
                assert status['running'] and status['remaining_s'] > 0 and status['source'] == 'donation'
                break
            time.sleep(2)
        else:
            raise AssertionError('Mock donation did not reach the simulated ESP within 80s')
        code, _ = request('/api/stop', 'POST', {}, csrf)
        assert code == 200
        print('PASS: local mock donation reached firmware and switched on the Mega power relay')

    code, _ = request('/api/stop', 'POST', {}, csrf)
    assert code == 200
    code, _ = request('/api/config', 'PUT', original, csrf)
    assert code == 200
    code, _ = request('/api/logout', 'POST', {}, csrf)
    assert code == 200
    code, _ = request('/api/status')
    assert code in (401, 403)
    print('PASS: logout invalidates session')


if __name__ == '__main__':
    main()
