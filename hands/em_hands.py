#!/usr/bin/env python3
"""[U-567][U-568] Hand control for Elemental MOBA: a program of its own (like em_face), started by the game only while
"Hand control" is on. It owns the camera, so it sends the face too (the same lines as em_face), then the hands.
It needs Python with the mediapipe and opencv packages (pip install mediapipe opencv-python).

    python3 em_hands.py --camera 0 [--camera-name NAME] [--face 1] [--models DIR]
    python3 em_hands.py --image FILE | --video FILE    a picture / a video file instead of the camera (tests)
    python3 em_hands.py --replay FILE                  [U-704] recorded landmarks (JSON lines) instead of the camera (no mediapipe needed)
    python3 em_hands.py --list                         the cameras (Linux: by name, none is opened)

The game names cameras as SDL does; OpenCV counts them its own way. On Linux the name is found among
/dev/videoN (/sys/class/video4linux/videoN/name); elsewhere --camera (the number) is used.

Lines on stdout (numbers only, never a picture), one frame = the K lines of its hands, then its F line:
    K score x0 y0 … x20 y20 X0 Y0 Z0 … X20 Y20 Z20     [U-704] one hand: its 21 points in the picture (x 0 … 1 as the camera gives
                                                       it, not mirrored; y in the same units: 0 … height / width) and in metres
                                                       around the hand. The game decides which hand it is (by where it is next to
                                                       the face) and what it shows.
    F face yaw pitch roll tx ty eyeL eyeR mouth gx gy nx   the face, as em_face (yaw > 0: the nose to the picture's right;
                                                       pitch > 0: looking up), nx = the nose in the picture (0 … 1)
    S fps camera                                        once a second: frames a second, the camera's name
    E message                                           a problem (then it stops: 2 no Python package, 3 models, 4 / 6 the camera)

A --replay line: {"t": s, "aspect": height / width, "face": {"m": 4×4, "lm": {"index": [x, y, z]}, "bs": {"jawOpen": v}} | null,
                  "hands": [{"score": v, "lm": [[x, y, z] × 21] (as MediaPipe: 0 … 1 both ways), "world": [[x, y, z] × 21]}]}
"""
import argparse
import json
import math
import os
import sys
import time


def say(line):
    sys.stdout.write(line + "\n")
    sys.stdout.flush()


def linux_cameras():
    """[U-635] (number, name) of each camera on Linux: the first video node of each device, read from /sys (none is opened)"""
    out = []
    base = "/sys/class/video4linux"
    if not os.path.isdir(base):
        return out
    for d in sorted(os.listdir(base), key=lambda n: int(n[5:]) if n[5:].isdigit() else 999):
        if not d.startswith("video") or not d[5:].isdigit():
            continue
        try:
            with open(os.path.join(base, d, "name")) as f:
                name = f.read().strip()
            with open(os.path.join(base, d, "index")) as f:
                if f.read().strip() != "0":  # a second node of the same camera (its metadata)
                    continue
        except OSError:
            continue
        out.append((int(d[5:]), name))
    return out


def pick_camera(number, name):
    """[U-635] what OpenCV opens: on Linux /dev/videoN with the name the game chose (SDL may add words to it), else the number"""
    if name and sys.platform.startswith("linux"):
        low = name.lower()
        for n, cam in linux_cameras():
            if cam.lower() == low or cam.lower() in low or low in cam.lower():
                return n, cam
    cams = linux_cameras()
    if cams and 0 <= number < len(cams):
        return cams[number][0], cams[number][1]
    return number, name or f"camera {number}"


def face_line(lm, bs, m):
    """the face as em_face sends it: the head's turn (degrees), where it is, the eyes, the mouth, the gaze, the nose.
    lm[i] = (x, y, z) in the picture; bs = the blendshapes by name; m = the 4 × 4 pose (MediaPipe's camera space: x right, y up,
    z towards the camera). [U-704] The turn is where the face's front (the matrix's third column) points: yaw = its sideways angle,
    pitch = its height — looking UP is plus, as em_face says it (atan2(m21, m22) gave minus: up and down were swapped)."""
    yaw = pitch = roll = 0.0
    if m is not None:
        nx_, ny_, nz_ = m[0][2], m[1][2], m[2][2]
        yaw = math.degrees(math.atan2(nx_, nz_))
        pitch = math.degrees(math.atan2(ny_, math.hypot(nx_, nz_)))
        roll = math.degrees(math.atan2(-m[1][0], m[0][0]))  # [U-704] as em_face: the eyes' line, clockwise in the picture = plus
    eye_l = 0.32 * (1 - bs.get("eyeBlinkLeft", 0.0))
    eye_r = 0.32 * (1 - bs.get("eyeBlinkRight", 0.0))
    mouth = bs.get("jawOpen", 0.0)
    face_w = max(1e-3, math.dist(lm[234][:2], lm[454][:2]))
    ex, ey = (lm[33][0] + lm[263][0]) / 2, (lm[33][1] + lm[263][1]) / 2
    tx, ty = (ex - 0.5) / face_w, (ey - 0.5) / face_w
    gx = gy = 0.0
    if 473 in lm or (isinstance(lm, list) and len(lm) > 473):  # the irises: where they are between the corners of each eye
        for iris, a, b in ((468, 33, 133), (473, 362, 263)):
            w = max(1e-3, lm[b][0] - lm[a][0])
            gx += ((lm[iris][0] - lm[a][0]) / w - 0.5) / 2
            gy += ((lm[iris][1] - (lm[a][1] + lm[b][1]) / 2) / w) / 2
    return f"F 1 {yaw:.2f} {pitch:.2f} {roll:.2f} {tx:.3f} {ty:.3f} {eye_l:.3f} {eye_r:.3f} {mouth:.3f} {gx:.3f} {gy:.3f} {lm[1][0]:.3f}"


def hand_line(score, lm, world, aspect):
    """[U-704] one hand as numbers: its 21 points in the picture (y × height / width: the same units both ways), then in metres"""
    a = " ".join(f"{p[0]:.3f} {p[1] * aspect:.3f}" for p in lm)
    b = " ".join(f"{p[0]:.4f} {p[1]:.4f} {p[2]:.4f}" for p in world)
    return f"K {score:.2f} {a} {b}"


def replay(path):
    """[U-704] recorded landmarks, at their own times (a test without a camera: the game runs this as it runs the camera)"""
    try:
        with open(path) as f:
            frames = [json.loads(s) for s in f if s.strip()]
    except (OSError, ValueError) as e:
        say(f"E replay: {e}")
        return 5
    t0 = time.monotonic()
    shown, counted = 0, t0
    for fr in frames:
        wait = fr.get("t", 0) - (time.monotonic() - t0)
        if wait > 0:
            time.sleep(wait)
        for h in fr.get("hands", []):
            say(hand_line(h.get("score", 1.0), h["lm"], h["world"], fr.get("aspect", 0.75)))
        fc = fr.get("face")
        if fc:
            say(face_line({int(k): v for k, v in fc["lm"].items()}, fc.get("bs", {}), fc.get("m")))
        else:
            say("F 0 0 0 0 0 0 0 0 0 0 0 0")
        shown += 1
        if time.monotonic() - counted >= 1.0:
            say(f"S {shown / (time.monotonic() - counted):.1f} replay")
            shown, counted = 0, time.monotonic()
    return 0


def main():
    ap = argparse.ArgumentParser()
    ap.add_argument("--camera", type=int, default=0)
    ap.add_argument("--camera-name", default="")
    ap.add_argument("--list", action="store_true")
    ap.add_argument("--face", type=int, default=1)
    ap.add_argument("--models", default=os.path.join(os.path.dirname(os.path.abspath(__file__)), "..", "hand_models"))
    ap.add_argument("--image", default="")
    ap.add_argument("--video", default="")
    ap.add_argument("--replay", default="")
    a = ap.parse_args()
    if a.replay:
        return replay(a.replay)
    if a.list:  # [U-635] diagnostics
        cams = linux_cameras()
        if not cams and not sys.platform.startswith("linux"):
            try:
                import cv2
            except ImportError as e:
                say(f"E Python has no {e.name}: pip install mediapipe opencv-python")
                return 2
            for i in range(5):  # elsewhere OpenCV only knows numbers: try the first few
                c = cv2.VideoCapture(i)
                if c.isOpened():
                    cams.append((i, f"camera {i}"))
                c.release()
        for n, name in cams:
            say(f"C {n} {name}")
        if not cams:
            say("E no camera found")
        return 0 if cams else 4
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
    cam_name = os.path.basename(a.video or a.image)
    frame_s = 0.0
    if a.video:  # [U-704] a video file, at its own speed
        cap = cv2.VideoCapture(a.video)
        if not cap.isOpened():
            say(f"E the video {a.video} cannot be read")
            return 5
        frame_s = 1.0 / (cap.get(cv2.CAP_PROP_FPS) or 30.0)
    elif not a.image:
        number, cam_name = pick_camera(a.camera, a.camera_name)
        cap = cv2.VideoCapture(number, cv2.CAP_V4L2) if sys.platform.startswith("linux") else cv2.VideoCapture(number)
        cap.set(cv2.CAP_PROP_FRAME_WIDTH, 640)
        cap.set(cv2.CAP_PROP_FRAME_HEIGHT, 480)
        if not cap.isOpened():
            say(f"E camera {cam_name} cannot be opened")
            return 4
    t0 = time.monotonic()
    frames, counted, index = 0, t0, 0
    while True:
        if a.image:
            frame = cv2.imread(a.image)
            if frame is None:
                say("E no picture")
                return 5
        else:
            ok, frame = cap.read()
            if not ok:
                if a.video:
                    return 0
                say("E the camera gives no picture")
                return 6
        if a.video:  # the file's own clock: a frame each 1 / fps
            index += 1
            wait = index * frame_s - (time.monotonic() - t0)
            if wait > 0:
                time.sleep(wait)
            ms = int(index * frame_s * 1000)
        else:
            ms = int((time.monotonic() - t0) * 1000)
        rgb = cv2.cvtColor(frame, cv2.COLOR_BGR2RGB)
        img = mp.Image(image_format=mp.ImageFormat.SRGB, data=rgb)
        now = time.monotonic()
        hr = hands.detect(img) if a.image else hands.detect_for_video(img, ms)
        for i, lm in enumerate(hr.hand_landmarks):
            world = hr.hand_world_landmarks[i] if hr.hand_world_landmarks else lm
            score = hr.handedness[i][0].score if hr.handedness else 1.0
            say(hand_line(score, [(p.x, p.y, p.z) for p in lm], [(p.x, p.y, p.z) for p in world], frame.shape[0] / frame.shape[1]))
        if face:
            fr = face.detect(img) if a.image else face.detect_for_video(img, ms)
            if fr.face_landmarks:
                bs = {c.category_name: c.score for c in fr.face_blendshapes[0]} if fr.face_blendshapes else {}
                m = fr.facial_transformation_matrixes[0] if fr.facial_transformation_matrixes else None
                say(face_line([(p.x, p.y, p.z) for p in fr.face_landmarks[0]], bs, m))
            else:
                say("F 0 0 0 0 0 0 0 0 0 0 0 0")
        else:
            say("F 0 0 0 0 0 0 0 0 0 0 0 0")  # (the frame's end: the game reads the hands before it)
        if a.image:
            return 0
        frames += 1
        if now - counted >= 1.0:  # [U-635] the game shows it: the camera works, this fast
            say(f"S {frames / (now - counted):.1f} {cam_name}")
            frames, counted = 0, now


if __name__ == "__main__":
    sys.exit(main() or 0)
