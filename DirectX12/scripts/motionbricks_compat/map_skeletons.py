"""Target to source names from the saved Player retarget report."""
from scipy.spatial.transform import Rotation

BODY = dict(Wast="Hips", Spine="Spine1", Spine1="Spine2", Spine2="Chest", Neck="Neck1", Head="Head")
for suffix, side in (("L", "Left"), ("R", "Right")):
    for target, source in (("Shoulder", "Shoulder"), ("UpperArm", "Arm"), ("Forearm", "ForeArm"),
                           ("Hand", "Hand"), ("UpperLeg", "Leg"), ("Foreleg", "Shin"),
                           ("Foot", "Foot"), ("Toe", "ToeBase")):
        BODY[f"{target}_{suffix}"] = side + source


def quat_matrix(xyzw):
    return Rotation.from_quat(xyzw).as_matrix()
