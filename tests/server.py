"""A small server for the tests. It answers with what it was sent."""

import gzip
import json
import time
from http.server import BaseHTTPRequestHandler, ThreadingHTTPServer
from urllib.parse import parse_qs, urlsplit

PORT = 8765


class Handler(BaseHTTPRequestHandler):
    """Echoes each request as JSON, with a few special paths."""

    protocol_version = "HTTP/1.1"

    def log_message(self, *args):
        """Stays quiet."""

    @staticmethod
    def token(form):
        """Gives a token that tells how it was asked for.

        Args:
            form: The fields that were sent, as lists of values.

        Returns:
            The fields of an OAuth 2.0 token reply.
        """
        name = form["grant_type"][0]
        if "code" in form:
            name += "-" + form["code"][0]
        return {"access_token": f"for-{name}", "expires_in": 3600}

    def events(self):
        """Sends an event stream, one event at a time."""
        self.send_response(200)
        self.send_header("Content-Type", "text/event-stream")
        self.send_header("Connection", "close")
        self.end_headers()
        for i in range(8):
            self.wfile.write(f"data: tick {i}\n\n".encode())
            self.wfile.flush()
            time.sleep(1)
        self.close_connection = True

    def answer(self):
        """Writes the reply for the current request."""
        size = int(self.headers.get("Content-Length") or 0)
        body = self.rfile.read(size).decode("utf-8", "replace")
        sent = {
            "method": self.command,
            "path": self.path,
            "headers": dict(self.headers),
            "body": body,
        }
        out = json.dumps(sent, ensure_ascii=False).encode()
        status, extra = 200, {"Content-Type": "application/json"}
        if self.path == "/moved":
            status, out, extra["Location"] = 302, b"", "/after"
        elif self.path == "/gzip":
            out, extra["Content-Encoding"] = gzip.compress(out), "gzip"
        elif self.path == "/binary":
            out, extra["Content-Type"] = bytes(range(256)), "image/png"
        elif self.path == "/teapot":
            status = 418
        elif self.path == "/cookie":
            extra["Set-Cookie"] = "seen=yes; Max-Age=3600; Path=/"
        elif self.path == "/events":
            self.events()
            return
        elif self.path == "/token":
            out = json.dumps(self.token(parse_qs(body))).encode()
        elif self.path.startswith("/authorize?"):
            asked = parse_qs(urlsplit(self.path).query)
            back, state = asked["redirect_uri"][0], asked["state"][0]
            extra["Location"] = f"{back}?code=c0de&state={state}"
            status, out = 302, b""
        self.send_response(status)
        for name, value in extra.items():
            self.send_header(name, value)
        self.send_header("Content-Length", str(len(out)))
        self.end_headers()
        if self.command != "HEAD":
            self.wfile.write(out)

    do_GET = do_POST = do_PUT = do_PATCH = answer
    do_DELETE = do_HEAD = do_OPTIONS = answer


if __name__ == "__main__":
    ThreadingHTTPServer(("127.0.0.1", PORT), Handler).serve_forever()
