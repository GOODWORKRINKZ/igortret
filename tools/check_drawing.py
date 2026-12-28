"""Optional acceptance test of a *dedicated* real Igortret in its trusted LAN.
Requires playwright and a local Chromium browser. This replaces the screen temporarily;
use --on-device only when its current user has finished. Never reads personal cards.
"""
import argparse
import base64
import http.client
import json
import time
from urllib.parse import urlsplit
from playwright.sync_api import sync_playwright, expect


def main():
    parser = argparse.ArgumentParser(description=__doc__)
    parser.add_argument('--on-device', action='store_true', required=True)
    parser.add_argument('--host', default='igortret.local')
    parser.add_argument('--channel', default='msedge')
    args = parser.parse_args()
    addr = urlsplit('http://' + args.host)
    if addr.username or addr.password or addr.path or addr.query or addr.fragment:
        parser.error('Expected a local host, optionally with its port')

    def get(path):
        connection = http.client.HTTPConnection(addr.hostname, addr.port or 80, timeout=8)
        try:
            connection.request('GET', path, headers={'Connection': 'close'})
            response = connection.getresponse()
            assert response.status == 200, (path, response.status)
            content = response.read()
            return json.loads(content) if path != '/api/frame' else content
        finally:
            connection.close()

    before = get('/api/status')
    assert before.get('product') == 'igortret'
    assert (before['canvasWidth'], before['canvasHeight']) == (64, 64)
    assert not before['streaming'] and before['power']['on']
    assert before['guest']['showing'] == 'face' and before['guest']['onScreen'] and not before['guest']['checking']
    with sync_playwright() as playwright:
        browser = playwright.chromium.launch(channel=args.channel, headless=True, timeout=45000,
                                             args=['--disable-gpu', '--no-proxy-server', '--no-first-run'])
        try:
            page = browser.new_page(viewport={'width': 393, 'height': 850}, device_scale_factor=1)
            problems = []
            page.on('pageerror', lambda error: problems.append(str(error)))
            page.set_default_timeout(14000)
            page.goto('http://' + args.host + '/draw', wait_until='domcontentloaded')
            expect(page).to_have_title('Игортрет · мастерская')
            reply = page.get_by_role('status')
            expect(reply).to_have_text('Рамка на связи.', timeout=12000)
            page.locator('#seconds').fill('30')
            canvas = page.locator('#pad')

            def stroke(x1, y1, x2, y2):
                canvas.scroll_into_view_if_needed()
                box = canvas.bounding_box()
                def go(x, y, steps):
                    page.mouse.move(box['x'] + (x + 0.5) * box['width'] / 64,
                                    box['y'] + (y + 0.5) * box['height'] / 64, steps=steps)
                go(x1, y1, 1)
                page.mouse.down()
                go(x2, y2, 6)
                page.mouse.up()

            def round_trip(action, kind='picture'):
                path = '/api/display/picture' if kind == 'picture' else '/api/display'
                def match(response):
                    return response.request.method == 'POST' and urlsplit(response.url).path == path
                with page.expect_response(match, timeout=15000) as listener:
                    action()
                response = listener.value
                assert response.status == 200, response.status
                revision = response.json()['revision']
                expect(reply).to_have_text('Кадр передан на панели.', timeout=12000)
                status = get('/api/display')
                assert status['presented'] == status['revision'] == revision and status['showing'] == kind
                if kind != 'picture':
                    return None
                result = get('/api/frame')
                drawing = canvas.evaluate("""e => {
                    const rgba = e.getContext('2d').getImageData(0,0,64,64).data;
                    let rgb = '';
                    for (let i=0; i<rgba.length; i+=4) rgb += String.fromCharCode(rgba[i],rgba[i+1],rgba[i+2]);
                    return btoa(rgb);
                }""")
                assert len(result) == 12288 and result == base64.b64decode(drawing)
                return result

            first = round_trip(lambda: stroke(8, 8, 45, 44))
            assert 10 < first.count(255) < 500
            second = round_trip(lambda: stroke(45, 44, 52, 11))
            assert second != first
            restored = round_trip(lambda: page.locator('#undo').click())
            assert restored == first
            page.locator('#erase').click()
            erased = round_trip(lambda: stroke(14, 14, 27, 27))
            assert erased != first and erased.count(255) < first.count(255)
            empty = round_trip(lambda: page.locator('#blank').click())
            assert not any(empty)
            print('Two strokes, undo, eraser and clear: all 12288 bytes match on each step.')
            # No photographs or browser files: one synthetic PNG is made in memory.
            sample_png = page.evaluate("""() => {
                const c = document.createElement('canvas'); c.width=32; c.height=16;
                const ctx = c.getContext('2d'); ctx.fillStyle='#285ea8'; ctx.fillRect(0,0,32,16);
                ctx.fillStyle='#e89140'; ctx.fillRect(1,2,11,6); return c.toDataURL().split(',')[1];
            }""")
            png = {'name':'demo.png','mimeType':'image/png','buffer':base64.b64decode(sample_png)}
            imported = round_trip(lambda: page.locator('#file').set_input_files(png))
            assert any(imported) and not any(imported[:16*64*3])
            page.locator('#words').fill('Ш1 П2 Б3')
            page.locator('#seconds').fill('4')
            round_trip(lambda: page.locator('#say').click(), 'text')
            round_trip(lambda: page.locator('#victory').click(), 'scene')
            round_trip(lambda: page.locator('#support').click(), 'scene')
            round_trip(lambda: page.locator('#face').click(), 'face')
            after = get('/api/status')
            assert not problems, problems
            assert after['uptimeSeconds'] >= before['uptimeSeconds'] and after['resetReason'] == before['resetReason']
            print('Image import, text, both postcards and face passed; no page errors or reset.')
            print('Uptime:', before['uptimeSeconds'], '->', after['uptimeSeconds'])
        finally:
            browser.close()


if __name__ == '__main__':
    main()
