#!/usr/bin/env python3
"""[U-567][U-568] Hand control for Elemental MOBA: a program of its own (like em_face), started by the game only while
"Hand control" is on. It owns the camera, so it sends the face too (the same lines as em_face), then the hands.
It needs Python with the mediapipe and opencv packages (pip install mediapipe opencv-python).

    python3 em_hands.py --camera 0 [--face 1] [--gestures 0] [--models DIR] [--image FILE]

Lines on stdout (numbers only, never a picture):
    F face yaw pitch roll tx ty eyeL eyeR mouth gx gy    the face, as em_face
    H side pose f0 f1 f2 f3 f4 x y                       side L / R (the person's own hand), pose U up / F flat / N other,
                                                          f = 1 folded / 0 open (thumb … little finger), x y = the wrist (0 … 1)
    G name                                                experimental gestures: push, push2, sweep, rise, slam
    E message                                             a problem
"""
import argparse
import math
import os
import sys
import time
from collections import deque


def say(line):
    sys.stdout.write(line + "\n")
    sys.stdout.flush()


def main():
    ap = argparse.ArgumentParser()
    ap.add_argument("--camera", type=int, default=0)
    ap.add_argument("--face", type=int, default=1)
    ap.add_argument("--gestures", type=int, default=0)
    ap.add_argument("--models", default=os.path.join(os.path.dirname(os.path.abspath(__file__)), "..", "hand_models"))
    ap.add_argument("--image", default="")
    a = ap.parse_args()
    if hasattr(os, "sched_setaffinity"):  # its own part of the processor: the last two cores (the game keeps the first ones)
        try:
            n = os.cpu_count() or 1
            os.sched_setaffinity(0, {max(0, n - 2), n - 1} if n > 2 else {0})
        except OSError:
            pass
    try:
        import cv2
        import mediapipe as mp
        from mediapipe.tasks.python import BaseOptions, vision
    except ImportError as e:
        say(f"E Python has no {e.name}: pip install mediapipe opencv-python")
        return 2
    mode = vision.RunningMode.IMAGE if a.image else vision.RunningMode.VIDEO
    try:
        hands = vision.HandLandmarker.create_from_options(vision.HandLandmarkerOptions(
            base_options=BaseOptions(model_asset_path=os.path.join(a.models, "hand_landmarker.task")), running_mode=mode, num_hands=2,
            min_hand_detection_confidence=0.5, min_hand_presence_confidence=0.5, min_tracking_confidence=0.5))
        face = vision.FaceLandmarker.create_from_options(vision.FaceLandmarkerOptions(
            base_options=BaseOptions(model_asset_path=os.path.join(a.models, "face_landmarker.task")), running_mode=mode, num_faces=1,
            output_face_blendshapes=True, output_facial_transformation_matrixes=True)) if a.face else None
    except Exception as e:  # noqa: BLE001 (any problem with the models: say it, stop)
        say(f"E models: {e}")
        return 3
    cap = None
    if not a.image:
        cap = cv2.VideoCapture(a.camera)
        cap.set(cv2.CAP_PROP_FRAME_WIDTH, 640)
        cap.set(cv2.CAP_PROP_FRAME_HEIGHT, 480)
        if not cap.isOpened():
            say(f"E camera {a.camera} cannot be opened")
            return 4
    hist = {"L": deque(), "R": deque()}  # (time, x, y, size) of each hand, for the gestures
    last_gesture = 0.0
    t0 = time.monotonic()
    while True:
        if a.image:
            frame = cv2.imread(a.image)
            if frame is None:
                say("E no picture")
                return 5
        else:
            ok, frame = cap.read()
            if not ok:
                say("E the camera gives no picture")
                return 6
        rgb = cv2.cvtColor(frame, cv2.COLOR_BGR2RGB)
        img = mp.Image(image_format=mp.ImageFormat.SRGB, data=rgb)
        ms = int((time.monotonic() - t0) * 1000)
        now = time.monotonic()
        if face:
            fr = face.detect(img) if a.image else face.detect_for_video(img, ms)
            if fr.face_landmarks:
                say(face_line(fr))
            else:
                say("F 0 0 0 0 0 0 0 0 0 0 0")
        hr = hands.detect(img) if a.image else hands.detect_for_video(img, ms)
        seen = set()
        for i, lm in enumerate(hr.hand_landmarks):
            label = hr.handedness[i][0].category_name  # MediaPipe expects a mirrored picture: on a plain camera picture the label is the other hand
            side = "L" if label == "Right" else "R"
            if side in seen:
                continue
            seen.add(side)
            world = hr.hand_world_landmarks[i] if hr.hand_world_landmarks else lm
            pose, folded = hand_shape(world)
            say(f"H {side} {pose} {' '.join('1' if f else '0' for f in folded)} {lm[0].x:.3f} {lm[0].y:.3f}")
            size = math.dist((lm[0].x, lm[0].y), (lm[9].x, lm[9].y))
            h = hist[side]
            h.append((now, lm[0].x, lm[0].y, size))
            while h and now - h[0][0] > 0.35:
                h.popleft()
        for side in ("L", "R"):
            if side not in seen:
                hist[side].clear()
        if a.gestures and now - last_gesture > 0.7:
            g = gesture(hist)
            if g:
                last_gesture = now
                for h in hist.values():
                    h.clear()
                say(f"G {g}")
        if a.image:
            return 0


def face_line(fr):
    """the face as em_face sends it: the head's turn (degrees), where it is, the eyes, the mouth, the gaze"""
    lm = fr.face_landmarks[0]
    yaw = pitch = roll = 0.0
    if fr.facial_transformation_matrixes:
        m = fr.facial_transformation_matrixes[0]
        yaw = math.degrees(math.atan2(-m[2][0], math.hypot(m[2][1], m[2][2])))
        pitch = math.degrees(math.atan2(m[2][1], m[2][2]))
        roll = math.degrees(math.atan2(m[1][0], m[0][0]))
    bs = {c.category_name: c.score for c in fr.face_blendshapes[0]} if fr.face_blendshapes else {}
    eye_l = 0.32 * (1 - bs.get("eyeBlinkLeft", 0.0))
    eye_r = 0.32 * (1 - bs.get("eyeBlinkRight", 0.0))
    mouth = bs.get("jawOpen", 0.0)
    face_w = max(1e-3, math.dist((lm[234].x, lm[234].y), (lm[454].x, lm[454].y)))
    ex, ey = (lm[33].x + lm[263].x) / 2, (lm[33].y + lm[263].y) / 2
    tx, ty = (ex - 0.5) / face_w, (ey - 0.5) / face_w
    gx = gy = 0.0
    if len(lm) > 473:  # the irises: where they are between the corners of each eye
        for iris, a, b in ((468, 33, 133), (473, 362, 263)):
            w = max(1e-3, lm[b].x - lm[a].x)
            gx += ((lm[iris].x - lm[a].x) / w - 0.5) / 2
            gy += ((lm[iris].y - (lm[a].y + lm[b].y) / 2) / w) / 2
    return f"F 1 {yaw:.2f} {pitch:.2f} {roll:.2f} {tx:.3f} {ty:.3f} {eye_l:.3f} {eye_r:.3f} {mouth:.3f} {gx:.3f} {gy:.3f}"


def hand_shape(p):
    """U = the hand up (fingers to the sky), F = flat (the palm to the ground), N = other; and which fingers are folded"""
    def v(a, b):
        return (p[b].x - p[a].x, p[b].y - p[a].y, p[b].z - p[a].z)

    def norm(x):
        return math.sqrt(x[0] ** 2 + x[1] ** 2 + x[2] ** 2) or 1e-6

    def d(a, b):
        return norm(v(a, b))
    up = v(0, 9)
    a, b = v(0, 5), v(0, 17)
    n = (a[1] * b[2] - a[2] * b[1], a[2] * b[0] - a[0] * b[2], a[0] * b[1] - a[1] * b[0])
    pose = "N"
    if -up[1] > 0.75 * norm(up):  # (y goes down in the picture)
        pose = "U"
    elif abs(n[1]) > 0.7 * norm(n):
        pose = "F"
    folded = [d(4, 17) < d(3, 17) * 0.95 or d(4, 9) < d(2, 9) * 0.8]
    for tip, pip in ((8, 6), (12, 10), (16, 14), (20, 18)):
        folded.append(d(0, tip) < d(0, pip) * 1.05)
    return pose, folded


def gesture(hist):
    """[U-568] whole movements of the arms, as benders move: a push forward, a sweep, raising, slamming down"""
    moves = {}
    for side, h in hist.items():
        if len(h) < 4:
            continue
        (t0, x0, y0, s0), (t1, x1, y1, s1) = h[0], h[-1]
        dt = max(1e-3, t1 - t0)
        moves[side] = ((x1 - x0) / dt, (y1 - y0) / dt, (s1 / max(1e-3, s0) - 1) / dt)
    if not moves:
        return ""
    pushes = [s for s, (_, _, g) in moves.items() if g > 1.4]
    if len(pushes) == 2:
        return "push2"
    if pushes:
        return "push"
    for vx, vy, _ in moves.values():
        if abs(vx) > 1.6 and abs(vx) > abs(vy) * 1.5:
            return "sweep"
        if vy < -1.6 and -vy > abs(vx) * 1.5:
            return "rise"
        if vy > 1.6 and vy > abs(vx) * 1.5:
            return "slam"
    return ""


if __name__ == "__main__":
    sys.exit(main() or 0)
