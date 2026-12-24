#!/usr/bin/env python3
# SPDX-License-Identifier: GPL-3.0-or-later
"""Serves the browser build, and never lets the browser keep an old copy: tools/serve.py [PORT]"""
import functools, http.server, os, sys


class Fresh(http.server.SimpleHTTPRequestHandler):
    def end_headers(self):
        self.send_header('Cache-Control', 'no-store')
        super().end_headers()


port = int(sys.argv[1]) if len(sys.argv) > 1 else 8100
www = os.path.join(os.path.dirname(os.path.abspath(__file__)), '..', 'build-web', 'www')
print('http://localhost:%d' % port)
http.server.ThreadingHTTPServer(('127.0.0.1', port), functools.partial(Fresh, directory=www)).serve_forever()
