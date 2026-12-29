#!/usr/bin/env python3
"""Train TITAN's (768 -> 128) x 2 -> 1 network from `titan datagen` files.

    pip install numpy scipy
    python3 tools/train.py --out net/titan.nnue data1.bin data2.bin ...

Runs on a CPU. The target blends the search score with the game result.
"""
import argparse
import hashlib
import json
import struct
import time

import numpy as np
from scipy import sparse

HIDDEN, QA, QB, SCALE = 128, 255, 64, 400
RECORD = np.dtype([("feature", "<u2", 32), ("count", "u1"), ("stm", "u1"),
                   ("score", "<i2"), ("result", "u1"), ("pad", "u1")])
assert RECORD.itemsize == 70


def load(paths):
    return np.concatenate([np.fromfile(p, dtype=RECORD) for p in paths])


def batch(data, rows, mirror):
    """Sparse inputs for data[rows]; mirror[i] reflects position i left to right."""
    d = data[rows]
    feature = d["feature"].astype(np.int32)
    feature ^= np.where(mirror, 7, 0)[:, None]
    colour_type, square = feature // 64, feature % 64
    other = ((colour_type + 6) % 12) * 64 + (square ^ 56)  # Black's view
    black = d["stm"].astype(bool)[:, None]
    used = np.arange(32)[None, :] < d["count"][:, None]
    indptr = np.concatenate([[0], np.cumsum(d["count"], dtype=np.int64)])

    def matrix(columns):
        values = columns[used]
        return sparse.csr_matrix((np.ones(len(values), np.float32), values, indptr),
                                 shape=(len(d), 768))

    return (matrix(np.where(black, other, feature)),
            matrix(np.where(black, feature, other)))


def labels(data):
    """Search score and game result from the side to move's point of view."""
    white = data["stm"] == 0
    score = np.where(white, data["score"], -data["score"].astype(np.int32)).astype(np.float32)
    result = np.where(white, data["result"], 2 - data["result"].astype(np.int32))
    return score, result.astype(np.float32) / 2


def sigmoid(x):
    return 1.0 / (1.0 + np.exp(-x))


class Adam:
    def __init__(self, params):
        self.params = params
        self.m = [np.zeros_like(p) for p in params]
        self.v = [np.zeros_like(p) for p in params]
        self.t = 0

    def step(self, grads, lr):
        self.t += 1
        for p, g, m, v in zip(self.params, grads, self.m, self.v):
            m *= 0.9
            m += 0.1 * g
            v *= 0.999
            v += 0.001 * g * g
            p -= lr * (m / (1 - 0.9 ** self.t)) / (np.sqrt(v / (1 - 0.999 ** self.t)) + 1e-8)


def forward(params, xu, xt):
    w, b, v, c = params
    au, at = xu @ w + b, xt @ w + b
    hu, ht = np.clip(au, 0, 1), np.clip(at, 0, 1)
    y = (hu * hu) @ v[0] + (ht * ht) @ v[1] + c[0]
    return y, hu, ht


def main():
    ap = argparse.ArgumentParser()
    ap.add_argument("data", nargs="+")
    ap.add_argument("--out", required=True)
    ap.add_argument("--epochs", type=int, default=30)
    ap.add_argument("--batch", type=int, default=16384)
    ap.add_argument("--lr", type=float, default=0.01)
    ap.add_argument("--result-weight", type=float, default=0.1)
    ap.add_argument("--weight-decay", type=float, default=0.01)
    ap.add_argument("--no-mirror", action="store_true")
    ap.add_argument("--hidden", type=int, default=128, help="must match HIDDEN in src/nnue.h")
    ap.add_argument("--seed", type=int, default=1)
    args = ap.parse_args()
    global HIDDEN
    HIDDEN = args.hidden

    data = load(args.data)
    score, result = labels(data)
    target = ((1 - args.result_weight) * sigmoid(score / SCALE)
              + args.result_weight * result).astype(np.float32)
    rng = np.random.default_rng(args.seed)
    order = rng.permutation(len(data))
    held = max(1, min(len(data) // 20, 200000))
    valid, train = order[:held], order[held:]
    xv = batch(data, valid, np.zeros(len(valid), bool))
    print(f"positions: {len(train)} training, {len(valid)} validation", flush=True)

    params = [rng.uniform(-0.1, 0.1, (768, HIDDEN)).astype(np.float32),
              np.zeros(HIDDEN, np.float32),
              rng.uniform(-0.1, 0.1, (2, HIDDEN)).astype(np.float32),
              np.zeros(1, np.float32)]
    adam = Adam(params)
    history = []
    for epoch in range(1, args.epochs + 1):
        start, total = time.time(), 0.0
        lr = args.lr * (0.1 ** (max(0, epoch - args.epochs // 2) / (args.epochs / 2)))
        rng.shuffle(train)
        for i in range(0, len(train), args.batch):
            rows = train[i:i + args.batch]
            # Each time round, half of the positions are seen mirrored.
            mirror = (rng.random(len(rows)) < 0.5) & (not args.no_mirror)
            xu, xt = batch(data, rows, mirror)
            y, hu, ht = forward(params, xu, xt)
            p = sigmoid(y)
            error = p - target[rows]
            total += float(error @ error)
            dy = (2 * error * p * (1 - p) / len(rows)).astype(np.float32)
            w, b, v, c = params
            du = dy[:, None] * v[0] * 2 * hu * ((hu > 0) & (hu < 1))
            dt = dy[:, None] * v[1] * 2 * ht * ((ht > 0) & (ht < 1))
            adam.step([np.asarray(xu.T @ du + xt.T @ dt, dtype=np.float32),
                       du.sum(0) + dt.sum(0),
                       np.stack([(hu * hu).T @ dy, (ht * ht).T @ dy]),
                       np.array([dy.sum()], np.float32)], lr)
            params[0] *= 1 - lr * args.weight_decay
            # Keep weights inside what the integer inference can represent.
            np.clip(params[0], -1.98, 1.98, out=params[0])
            np.clip(params[2], -127 / QB, 127 / QB, out=params[2])
        y, _, _ = forward(params, *xv)
        vloss = float(np.mean((sigmoid(y) - target[valid]) ** 2))
        history.append({"epoch": epoch, "train": total / len(train), "valid": vloss})
        print(f"epoch {epoch:3d} lr {lr:.4f} train {total / len(train):.6f} "
              f"valid {vloss:.6f} seconds {time.time() - start:.0f}", flush=True)

    # Calibrate the output scale to the search scores, which the pruning margins assume.
    y = forward(params, *xv)[0] * SCALE
    wanted = np.clip(score[valid], -1500, 1500)
    near = np.abs(wanted) < 1000
    gain = float(np.clip((y[near] @ wanted[near]) / (y[near] @ y[near]), 0.3, 1.5))
    params[2] *= gain
    params[3] *= gain
    print(f"output scale calibration {gain:.3f}", flush=True)
    w, b, v, c = params
    with open(args.out, "wb") as f:
        f.write(b"TTN1" + struct.pack("<i", HIDDEN))
        for array, scale in ((w, QA), (b, QA), (v, QB)):
            f.write(np.round(array * scale).astype("<i2").tobytes())
        f.write(struct.pack("<i", int(round(float(c[0]) * QA * QB))))
    with open(args.out + ".json", "w") as f:
        json.dump({"args": vars(args), "positions": len(target), "history": history,
                   "data_sha256": {p: hashlib.sha256(open(p, "rb").read()).hexdigest()
                                   for p in args.data}}, f, indent=1)


if __name__ == "__main__":
    main()
