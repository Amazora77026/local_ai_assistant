"""Isolated CPU voice worker. Input is UTF-8 JSON lines, audio stays in RAM."""
import ctypes
import io
import json
import os
import re
import sys
import threading
import wave
from pathlib import Path

RATE = 24000
model = None


SMALL = "ноль один два три четыре пять шесть семь восемь девять десять одиннадцать двенадцать тринадцать четырнадцать пятнадцать шестнадцать семнадцать восемнадцать девятнадцать".split()
TENS = "_ _ двадцать тридцать сорок пятьдесят шестьдесят семьдесят восемьдесят девяносто".split()
HUNDREDS = "_ сто двести триста четыреста пятьсот шестьсот семьсот восемьсот девятьсот".split()
DAYS = "_ первое второе третье четвёртое пятое шестое седьмое восьмое девятое десятое одиннадцатое двенадцатое тринадцатое четырнадцатое пятнадцатое шестнадцатое семнадцатое восемнадцатое девятнадцатое двадцатое".split()
MONTHS = "_ января февраля марта апреля мая июня июля августа сентября октября ноября декабря".split()


def number(s):
    if len(s) > 3 or (len(s) > 1 and s.startswith("0")):
        return " ".join(SMALL[int(c)] for c in s)
    n = int(s)
    words = []
    if n >= 100:
        words.append(HUNDREDS[n // 100])
        n %= 100
    if n >= 20:
        words.append(TENS[n // 10])
        n %= 10
    if n or not words:
        words.append(SMALL[n])
    return " ".join(words)


def ordinal(n):
    if n <= 20:
        return DAYS[n]
    if n == 30:
        return "тридцатое"
    return TENS[n // 10] + " " + DAYS[n % 10]


def date_words(match):
    day, month, year = map(int, match.groups())
    if not (1 <= day <= 31 and 1 <= month <= 12 and 2001 <= year <= 2099):
        return match[0]
    y = year % 100
    if y < 32:
        ending = ordinal(y)
    elif y % 10:
        ending = TENS[y // 10] + " " + DAYS[y % 10]
    else:
        ending = "сороковое пятидесятое шестидесятое семидесятое восьмидесятое девяностое".split()[y // 10 - 4]
    ending = ending[:-2] + ("ьего" if ending.endswith("тье") else "ого")
    return f"{ordinal(day)} {MONTHS[month]} две тысячи {ending} года"


def spoken(text):
    text = re.sub(r"\b(\d\d)\.(\d\d)\.(\d{4})\b", date_words, text)
    text = re.sub(r"\d+", lambda m: number(m[0]), text)
    return text.replace("%", " процентов")


def synthesize(text):
    text = spoken(text)
    global model
    import torch
    if model is None:
        torch.set_num_threads(4)
        model = torch.package.PackageImporter("models/v4_ru.pt").load_pickle("tts_models", "model")
    with torch.inference_mode():
        samples = model.apply_tts(text=text, speaker="xenia", sample_rate=RATE)
    pcm = (samples.clamp(-1, 1) * 32767).short().numpy().tobytes()
    buf = io.BytesIO()
    with wave.open(buf, "wb") as wav:
        wav.setparams((1, 2, RATE, 0, "NONE", ""))
        wav.writeframes(pcm)
    return buf.getvalue(), len(pcm) / (RATE * 2)


def chunks(text):
    text = re.sub(r"\x60\x60\x60.*?\x60\x60\x60|https?://\S+", " ", text, flags=re.S)
    text = re.sub(r"[*_#\x60]", " ", text)
    for phrase in re.split(r"(?<=[.!?])\s+|\n+", text):
        phrase = " ".join(phrase.split())
        while len(phrase) > 180:
            split = phrase.rfind(" ", 0, 181)
            if split < 1:
                split = 180
            yield phrase[:split]
            phrase = phrase[split:].strip()
        if any(c.isalnum() for c in phrase):
            yield phrase


def serve():
    import torch  # Initialize on the main thread before blocking on stdin.
    play = ctypes.WinDLL("winmm").PlaySoundW
    play.argtypes = (ctypes.c_void_p, ctypes.c_void_p, ctypes.c_uint)
    lock = threading.Condition()
    generation = 0
    pending = None

    def run():
        nonlocal pending
        while True:
            with lock:
                lock.wait_for(lambda: pending is not None)
                text, ticket = pending, generation
                pending = None
            try:
                for phrase in chunks(text):
                    data, seconds = synthesize(phrase)
                    audio = ctypes.create_string_buffer(data)
                    with lock:
                        if ticket != generation:
                            break
                        if os.environ.get("ASSISTANT_TTS_TEST") == "1":
                            Path("build/tts-gui-test.wav").write_bytes(data)
                            continue
                        if not play(audio, None, 0x0007):  # ASYNC | NODEFAULT | MEMORY
                            raise RuntimeError("Playback failed")
                        lock.wait_for(lambda: ticket != generation, seconds + .1)
                        play(None, None, 0)
                        if ticket != generation:
                            break
                if ticket == generation:
                    print("done", flush=True)
            except Exception as exc:
                print("error", flush=True)
                print(exc, file=sys.stderr)

    threading.Thread(target=run, daemon=True).start()
    for line in sys.stdin.buffer:
        request = json.loads(line)
        with lock:
            generation += 1
            play(None, None, 0)
            pending = request.get("text")
            lock.notify_all()


if __name__ == "__main__":
    if len(sys.argv) == 2:
        data, duration = synthesize("Привет! Я готов отвечать голосом. Чем могу помочь?")
        Path(sys.argv[1]).write_bytes(data)
        print(duration)
    else:
        serve()
