"""Run the C statistics tool and request a local teaching report from Ollama."""
import argparse
import json
import subprocess
import sys
import urllib.request
from pathlib import Path


def main():
    root = Path(__file__).resolve().parent
    parser = argparse.ArgumentParser()
    parser.add_argument("data", type=Path, nargs="?", default=root / "guangzhou_sample.csv")
    parser.add_argument("--model", default="qwen2.5:3b")
    parser.add_argument("--offline", action="store_true")
    args = parser.parse_args()
    try:
        result = subprocess.check_output(
            [root / "gradelab.exe", args.data, "--facts"], encoding="utf-8"
        )
        facts = json.loads(result)
    except (OSError, subprocess.CalledProcessError, ValueError) as exc:
        print(f"成绩工具运行失败：{exc}", file=sys.stderr)
        return 1
    print("[Agent → C 工具] 已读取汇总事实", flush=True)
    print(json.dumps(facts, indent=2), flush=True)
    if not facts["records"]:
        print("当前无成绩记录。")
        return 0
    if args.offline:
        print(f"[规则建议] 跟进 {facts['warning_count']} 名至少挂一科的学生，并按科目安排辅导。")
        return 0
    request = urllib.request.Request(
        "http://127.0.0.1:11434/api/chat",
        data=json.dumps({
            "model": args.model,
            "stream": False,
            "messages": [
                {"role": "system", "content": "你是教务助手。仅根据用户给出的聚合数字总结现状，并给出三条教学跟进建议。避免推断个体、原因或未来成绩。用中文回答。"},
                {"role": "user", "content": "以下是课程汇总。每科满分100，总分满分见 max_total。低于60为挂科，60至79为良好，80至100为优秀。warning_count 是至少挂一科的人数。missing 是该科待录入人数，不计入挂科或该科均分。average 为 null 表示没有已录入成绩。\n" + result},
            ],
        }, ensure_ascii=False).encode("utf-8"),
        headers={"Content-Type": "application/json"},
    )
    try:
        print(f"[Agent → Ollama] 请求 {args.model}", flush=True)
        with urllib.request.urlopen(request, timeout=90) as response:
            report = json.load(response)["message"]["content"].strip()
        if not report:
            raise ValueError("模型报告为空")
        print("[大模型报告]\n" + report)
    except (OSError, ValueError, KeyError, AttributeError, TypeError) as exc:
        print(f"本地模型请求失败：{exc}。可加 --offline 演示规则分析。", file=sys.stderr)
        return 2
    return 0


if __name__ == "__main__":
    raise SystemExit(main())
