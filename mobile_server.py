"""Serve the phone interface on the local network, with the C program handling grades."""
import argparse
import hmac
import json
import secrets
import socket
import subprocess
import sys
import threading
from http.server import BaseHTTPRequestHandler, ThreadingHTTPServer
from pathlib import Path
from urllib.parse import parse_qs, urlsplit

ROOT = Path(__file__).resolve().parent
CORE = ROOT / "GradeLab-MobileCore.exe"
STATIC = {
    "/": ("index.html", "text/html; charset=utf-8"),
    "/app.css": ("app.css", "text/css; charset=utf-8"),
    "/app.js": ("app.js", "text/javascript; charset=utf-8"),
}
MUTATIONS = {
    "/api/course": ("course", ("version", "name")),
    "/api/student": ("student", ("version", "id")),
    "/api/score": ("score", ("version", "id", "course", "score")),
    "/api/delete": ("delete", ("version", "id")),
}
STATUS = {0: 200, 2: 400, 3: 404, 5: 409, 6: 500}
AGENT_LOCK = threading.Lock()


class PhoneHandler(BaseHTTPRequestHandler):
    def reply(self, status, kind, content):
        self.send_response(status)
        self.send_header("Content-Type", kind)
        self.send_header("Content-Length", str(len(content)))
        self.send_header("Cache-Control", "no-store")
        self.send_header("X-Content-Type-Options", "nosniff")
        self.send_header("Referrer-Policy", "no-referrer")
        self.send_header("Content-Security-Policy",
                         "default-src 'self'; frame-ancestors 'none'; base-uri 'none'; form-action 'self'")
        self.end_headers()
        self.wfile.write(content)

    def json_reply(self, status, content):
        self.reply(status, "application/json; charset=utf-8",
                   json.dumps(content, ensure_ascii=False).encode("utf-8"))

    def authorized(self):
        supplied = self.headers.get("Authorization", "").encode("utf-8")
        if hmac.compare_digest(supplied, self.server.authorization):
            return True
        self.json_reply(401, {"error": "请输入电脑端显示的访问码。"})
        return False

    def run_core(self, *args):
        try:
            result = subprocess.run([CORE, self.server.data, *args], capture_output=True,
                                    encoding="utf-8", timeout=8, check=False)
            payload = json.loads(result.stdout)
            self.json_reply(STATUS.get(result.returncode, 500), payload)
        except (OSError, ValueError, subprocess.TimeoutExpired):
            self.json_reply(500, {"error": "电脑端成绩程序暂时不可用。"})

    def do_GET(self):
        target = urlsplit(self.path)
        if target.path in STATIC:
            name, kind = STATIC[target.path]
            self.reply(200, kind, (ROOT / "mobile" / name).read_bytes())
        elif target.path in ("/api/overview", "/api/detail"):
            if not self.authorized():
                return
            if target.path == "/api/overview":
                self.run_core("overview")
            else:
                identifier = parse_qs(target.query).get("id", [""])[0]
                if not identifier or len(identifier) > 23 or "\0" in identifier:
                    self.json_reply(400, {"error": "请输入有效学号。"})
                else:
                    self.run_core("detail", identifier)
        else:
            self.json_reply(404, {"error": "页面不存在。"})

    def do_POST(self):
        target = urlsplit(self.path).path
        if target not in MUTATIONS and target != "/api/agent":
            self.json_reply(404, {"error": "操作不存在。"})
            return
        if not self.authorized():
            return
        if self.headers.get_content_type() != "application/json":
            self.json_reply(415, {"error": "请求需要 JSON 格式。"})
            return
        try:
            length = int(self.headers["Content-Length"])
            if not 0 < length <= 4096:
                raise ValueError("length")
            self.connection.settimeout(10)
            body = json.loads(self.rfile.read(length))
            if not isinstance(body, dict):
                raise ValueError("object")
            if target in MUTATIONS:
                action, keys = MUTATIONS[target]
                arguments = []
                for key in keys:
                    value = body[key]
                    if key == "score" and value is None:
                        value = ""
                    if key in ("course", "score") and type(value) is int:
                        value = str(value)
                    if not isinstance(value, str) or len(value) > 64 or "\0" in value:
                        raise ValueError("argument")
                    arguments.append(value)
        except (KeyError, ValueError, TypeError, OSError):
            self.json_reply(400, {"error": "该请求含有无效内容。"})
            return
        if target == "/api/agent":
            self.run_agent()
        else:
            self.run_core(action, *arguments)

    def run_agent(self):
        if not AGENT_LOCK.acquire(blocking=False):
            self.json_reply(409, {"error": "已有一份模型报告正在生成。"})
            return
        try:
            result = subprocess.run([sys.executable, "-X", "utf8", ROOT / "ai_agent.py",
                                     self.server.data], capture_output=True, encoding="utf-8",
                                    timeout=100, check=False)
            marker = "[大模型报告]\n"
            if result.returncode == 0 and marker in result.stdout:
                self.json_reply(200, {"report": result.stdout.split(marker, 1)[1].strip()})
            elif result.returncode == 0:
                self.json_reply(200, {"report": "当前没有可分析的成绩记录。"})
            else:
                self.json_reply(503, {"error": "模型暂不可用。请在电脑上启动 Ollama 并下载模型。"})
        except (OSError, subprocess.TimeoutExpired):
            self.json_reply(503, {"error": "模型报告暂时无法生成。"})
        finally:
            AGENT_LOCK.release()

    def log_request(self, code="-", size="-"):
        # Keep student IDs in query strings out of the console log.
        pass


def main():
    parser = argparse.ArgumentParser()
    parser.add_argument("--data", type=Path, default=ROOT / "guangzhou_demo.csv")
    parser.add_argument("--host", default="0.0.0.0")
    parser.add_argument("--port", type=int, default=8765)
    args = parser.parse_args()
    if not CORE.is_file():
        parser.error("请先运行 build_gui.bat 编译.")
    if not args.data.exists():
        if args.data == ROOT / "guangzhou_demo.csv":
            sample = (ROOT / "guangzhou_sample.csv").read_bytes()
            try:
                with args.data.open("xb") as file:
                    file.write(sample)
            except FileExistsError:
                pass
        else:
            parser.error("该 CSV 文件不存在。")
    code = secrets.token_hex(6).upper()
    with ThreadingHTTPServer((args.host, args.port), PhoneHandler) as server:
        server.data = args.data.resolve()
        server.authorization = ("Bearer " + code).encode("ascii")
        port = server.server_port
        print(f"访问码  {code}\n电脑测试  http://127.0.0.1:{port}", flush=True)
        if args.host == "0.0.0.0":
            try:
                addresses = {address for address in socket.gethostbyname_ex(socket.gethostname())[2]
                             if not address.startswith(("127.", "169.254."))}
            except OSError:
                addresses = set()
            for address in sorted(addresses):
                print(f"手机访问  http://{address}:{port}", flush=True)
            if not addresses:
                print(f"未自动识别地址。请在电脑运行 ipconfig，查找 Wi-Fi 的 IPv4 地址，端口为 {port}。")
        elif args.host != "127.0.0.1":
            print(f"手机访问  http://{args.host}:{port}", flush=True)
        print("手机与电脑须连接同一可信 Wi-Fi。服务运行期间请保持此窗口打开。", flush=True)
        try:
            server.serve_forever()
        except KeyboardInterrupt:
            pass


if __name__ == "__main__":
    main()
