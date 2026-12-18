"""The host's voice (Chatterbox Turbo) and the ears that check it (Whisper base.en), both on the processor, offline."""
import os
import subprocess
import wave

import numpy as np
import onnxruntime as ort
from tokenizers import Tokenizer

import settings

RATE, START, STOP, SILENCE = 24000, 6561, 6562, 4299
THREADS = min(8, len(os.sched_getaffinity(0)))


def session(path):
    o = ort.SessionOptions()
    o.intra_op_num_threads = THREADS        # without a number it ties itself to every core and ignores our limit
    return ort.InferenceSession(str(path), o, providers=['CPUExecutionProvider'])


def load(path, rate):
    b = subprocess.run(['ffmpeg', '-v', 'error', '-i', str(path), '-f', 'f32le', '-ac', '1', '-ar', str(rate), '-'],
                       capture_output=True, check=True, stdin=subprocess.DEVNULL).stdout
    return np.frombuffer(b, np.float32)


def save(path, x):
    with wave.open(str(path), 'wb') as w:
        w.setnchannels(1)
        w.setsampwidth(2)
        w.setframerate(RATE)
        w.writeframes((np.clip(x, -1, 1) * 32767).astype('<i2').tobytes())


class Voice:
    def __init__(self, reference):
        c = settings.MODELS / 'chatterbox'
        self.decoder, self.embed, self.model = (session(c / f'{n}.onnx') for n in ('conditional_decoder', 'embed_tokens', 'language_model'))
        self.tokens = Tokenizer.from_file(str(c / 'tokenizer.json'))
        with wave.open(str(reference)) as w:
            if (w.getframerate(), w.getnchannels(), w.getsampwidth()) != (RATE, 1, 2):
                raise SystemExit(f'{reference}: the voice sample must be a 24 kHz mono 16-bit WAV')
            x = np.frombuffer(w.readframes(w.getnframes()), '<i2').astype(np.float32) / 32768
        self.manner, self.prefix, self.who, self.traits = session(c / 'speech_encoder.onnx').run(None, {'audio_values': x[None]})

    def say(self, text, seed, temperature, top_p, repetition):
        luck = np.random.default_rng(seed)
        x = self.embed.run(None, {'input_ids': np.array([self.tokens.encode(text).ids], dtype=np.int64)})[0]
        x = np.concatenate([self.manner, x], axis=1)
        n = x.shape[1]
        past = {i.name: np.zeros((1, 16, 0, 64), np.float32) for i in self.model.get_inputs() if 'past' in i.name}
        pos, said = np.arange(n)[None], [START]
        for _ in range(1000):
            out = self.model.run(None, {'inputs_embeds': x, 'attention_mask': np.ones((1, n), np.int64), 'position_ids': pos, **past})
            score = out[0][0, -1].astype(np.float64)
            u = np.unique(said)
            score[u] = np.where(score[u] < 0, score[u] * repetition, score[u] / repetition)
            order = np.argsort(-score)[:1000]
            p = np.exp((score[order] - score[order[0]]) / temperature)
            p /= p.sum()
            cut = int(np.searchsorted(np.cumsum(p), top_p)) + 1
            token = int(luck.choice(order[:cut], p=p[:cut] / p[:cut].sum()))
            if token == STOP:
                break
            said.append(token)
            past = dict(zip(past, out[1:]))
            x = self.embed.run(None, {'input_ids': np.array([[token]], dtype=np.int64)})[0]
            pos, n = np.array([[n]]), n + 1
        speech = np.array([[t for t in said[1:] if t < START] + [SILENCE] * 3], dtype=np.int64)
        return self.decoder.run(None, {'speech_tokens': np.concatenate([self.prefix, speech], axis=1),
                                       'speaker_embeddings': self.who, 'speaker_features': self.traits})[0].reshape(-1)


class Ears:
    def __init__(self):
        w = settings.MODELS / 'whisper'
        self.encoder, self.decoder = session(w / 'encoder_model.onnx'), session(w / 'decoder_model.onnx')
        self.tokens = Tokenizer.from_file(str(w / 'tokenizer.json'))
        hz = lambda m: np.where(m < 15, m * 200 / 3, 1000 * np.exp(np.log(6.4) / 27 * (m - 15)))
        p, f = hz(np.linspace(0, 15 + 27 * np.log(8) / np.log(6.4), 82)), np.linspace(0, 8000, 201)
        s, d = f[None] - p[:, None], np.diff(p)
        self.bands = np.maximum(0, np.minimum(s[:-2] / d[:-1, None], -s[2:] / d[1:, None])) * (2 / (p[2:] - p[:-2]))[:, None]

    def transcribe(self, x):
        x = np.pad(x[:480000], (0, max(0, 480000 - len(x))))
        frames = np.lib.stride_tricks.sliding_window_view(np.pad(x, 200, mode='reflect'), 400)[::160][:3000]
        m = np.log10(np.maximum((np.abs(np.fft.rfft(frames * np.hanning(401)[:-1], axis=1)) ** 2) @ self.bands.T, 1e-10)).T
        m = (np.maximum(m, m.max() - 8) + 4) / 4
        hidden = self.encoder.run(None, {'input_features': m[None].astype(np.float32)})[0]
        ids = [50257, 50362]
        while len(ids) < 220:
            score = self.decoder.run(['logits'], {'input_ids': np.array([ids], np.int64), 'encoder_hidden_states': hidden})[0][0, -1]
            if len(ids) > 2:
                score[50257:] = -1e9
            token = int(score.argmax())
            if token == 50256:
                break
            ids.append(token)
        return self.tokens.decode(ids[2:]).strip()
