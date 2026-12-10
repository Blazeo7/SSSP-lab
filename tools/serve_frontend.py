#!/usr/bin/env python3
"""Serves the static UI and tells it where the backend is.

The UI reads `config.js` before it starts. This server generates that file, so the UI defaults to
--api-url, or else to http://<host the page was loaded from>:<--api-port>/api.

  tools/serve_frontend.py [--host HOST] [--port PORT] [--api-port PORT | --api-url URL] [--dir DIR]

Defaults come from $SP_FRONTEND_HOST, $SP_FRONTEND_PORT, $SP_PORT (the backend's port) and $SP_API_URL.
"""

import argparse
import functools
import http.server
import json
import os
import pathlib
import socket


def main():
    env = os.environ.get
    parser = argparse.ArgumentParser(description="Serve the SSSP lab UI.")
    parser.add_argument("--host", default=env("SP_FRONTEND_HOST", "0.0.0.0"))
    parser.add_argument("--port", type=int, default=int(env("SP_FRONTEND_PORT", "5173")))
    parser.add_argument("--api-port", type=int, default=int(env("SP_PORT", "8080")))
    parser.add_argument("--api-url", default=env("SP_API_URL"))
    parser.add_argument("--dir", default=str(pathlib.Path(__file__).resolve().parent.parent / "frontend"))
    args = parser.parse_args()

    config = {"apiBase": args.api_url} if args.api_url else {"apiPort": args.api_port}
    config_js = f"window.spConfig = {json.dumps(config)};\n".encode()

    class Handler(http.server.SimpleHTTPRequestHandler):
        def do_GET(self):
            if self.path.split("?", 1)[0] != "/config.js":
                return super().do_GET()
            self.send_response(200)
            self.send_header("Content-Type", "text/javascript")
            self.send_header("Content-Length", str(len(config_js)))
            self.send_header("Cache-Control", "no-store")
            self.end_headers()
            self.wfile.write(config_js)

    class Server(http.server.ThreadingHTTPServer):
        # IPv6 hosts such as "::" need an AF_INET6 socket.
        address_family = socket.getaddrinfo(args.host, args.port, type=socket.SOCK_STREAM)[0][0]

    with Server((args.host, args.port), functools.partial(Handler, directory=args.dir)) as server:
        api = args.api_url or f"http://<this host>:{args.api_port}/api"
        print(f"SSSP lab UI on http://{args.host}:{args.port}/ (API: {api})", flush=True)
        server.serve_forever()


if __name__ == "__main__":
    main()
