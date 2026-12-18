"""Who writes the lines. Each function takes the standing instructions and one request, and returns the text.

The API keys come from config.toml or from the usual variables (ANTHROPIC_API_KEY, OPENAI_API_KEY). The two "-cli"
providers use a program already signed in on this computer: nothing of that login is read or stored here.
"""
import json
import os
import subprocess
import tempfile
from pathlib import Path

MODELS = {'anthropic': 'claude-opus-5-5', 'claude-cli': 'claude-opus-5-5', 'openai': 'gpt-6.3-astra', 'codex-cli': ''}


class NoAnswer(Exception):
    """No answer for now: internet, limit, login or key. It does not count as an attempt at the song."""


def anthropic(model, key, system, request):
    try:
        import anthropic as sdk
    except ImportError:
        raise NoAnswer('the "anthropic" package is missing: run "host.py setup"')
    try:
        client = sdk.Anthropic(api_key=key, timeout=90) if key else sdk.Anthropic(timeout=90)
        r = client.messages.create(model=model, max_tokens=4000, system=system, messages=[{'role': 'user', 'content': request}])
    except (sdk.AnthropicError, TypeError) as e:        # TypeError: no key and no login were found
        raise NoAnswer(str(e)[:200])
    return '' if r.stop_reason == 'refusal' else ''.join(b.text for b in r.content if b.type == 'text')


def openai(model, key, system, request):
    try:
        import openai as sdk
    except ImportError:
        raise NoAnswer('the "openai" package is missing: run "host.py setup"')
    try:
        client = sdk.OpenAI(api_key=key, timeout=90) if key else sdk.OpenAI(timeout=90)
        return client.responses.create(model=model, instructions=system, input=request, store=False).output_text
    except sdk.OpenAIError as e:
        raise NoAnswer(str(e)[:200])


def run(cmd, text, folder, env, timeout):
    try:
        return subprocess.run(cmd, input=text, capture_output=True, text=True, timeout=timeout, cwd=folder, env=env)
    except (OSError, subprocess.TimeoutExpired) as e:
        raise NoAnswer(str(e)[:200])


def claude_cli(model, key, system, request):
    """Claude Code, signed in with a claude.ai plan: no tools, no files read, no conversation kept."""
    env = {k: v for k, v in os.environ.items() if not k.startswith(('ANTHROPIC', 'CLAUDE'))}
    with tempfile.TemporaryDirectory() as d:
        try:
            login = json.loads(run(['claude', 'auth', 'status'], '', d, env, 30).stdout)
            # Only the plan. With it expired, another login kept on this computer could charge by use.
            if not (login.get('loggedIn') and login.get('authMethod') == 'claude.ai' and login.get('subscriptionType')):
                raise NoAnswer('Claude Code is not signed in with a plan: open "claude" and use /login')
            r = run(['claude', '-p', '--model', model, '--tools', '', '--safe-mode', '--strict-mcp-config', '--setting-sources', '',
                     '--no-session-persistence', '--output-format', 'json', '--system-prompt', system], request, d, env, 90)
            j = json.loads(r.stdout)
        except ValueError as e:
            raise NoAnswer(str(e)[:200])
    if r.returncode or j.get('is_error') or not isinstance(j.get('result'), str):
        raise NoAnswer(str(j.get('result') or r.stderr)[:200])
    return j['result']


def codex_cli(model, key, system, request):
    """Codex, with the login it already has: read-only, in an empty folder, no conversation kept."""
    env = {k: v for k, v in os.environ.items() if not k.startswith('OPENAI')}
    with tempfile.TemporaryDirectory() as d:
        answer = Path(d) / 'answer.txt'
        r = run(['codex', 'exec', '--ephemeral', '--ignore-user-config', '--ignore-rules', '--skip-git-repo-check', '--sandbox', 'read-only',
                 '--color', 'never', '--output-last-message', str(answer), *(['--model', model] if model else []), '-'],
                f'{system}\n\nDo not run any command and do not read any file. THE SONG:\n{request}', d, env, 180)
        if r.returncode or not answer.exists():
            raise NoAnswer((r.stderr or r.stdout).strip()[-200:])
        return answer.read_text()


def ask(options, system, request):
    provider = options['provider']
    write = {'anthropic': anthropic, 'openai': openai, 'claude-cli': claude_cli, 'codex-cli': codex_cli}.get(provider)
    if not write:
        raise NoAnswer('no AI is configured')
    return write(options['model'] or MODELS[provider], options['api_key'], system, request).strip().replace('’', "'")
