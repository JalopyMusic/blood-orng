"""Run the offscreen host with a loopback listener that counts every connection."""
from http.server import BaseHTTPRequestHandler, ThreadingHTTPServer
import os
import subprocess
import sys
import threading
import urllib.request

class Listener(ThreadingHTTPServer):
    hits = 0
    def get_request(self):
        client = super().get_request()
        self.hits += 1
        return client

class Test(BaseHTTPRequestHandler):
    def do_GET(self):
        self.send_response(200)
        self.send_header("Access-Control-Allow-Origin", "*")
        self.end_headers()
    def log_message(self, *args):
        pass

with Listener(("127.0.0.1", 0), Test) as server:
    threading.Thread(target=server.serve_forever, daemon=True).start()
    url = f"http://127.0.0.1:{server.server_port}/"
    with urllib.request.build_opener(urllib.request.ProxyHandler({})).open(url, timeout=2) as response:
        assert response.status == 200
    if server.hits != 1:
        sys.exit("Control request did not reach the witness")
    server.hits = 0
    result = subprocess.run(sys.argv[1:], env=dict(os.environ, WITNESS=url), timeout=45)
    server.shutdown()
    print("Listener saw 1 control request and", server.hits, "connections from the page")
    sys.exit(result.returncode or int(server.hits != 0))
