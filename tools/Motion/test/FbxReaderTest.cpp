#include <gtest/gtest.h>

#include <numbers>
#include <span>
#include <string>

#include "ClipFixture.h"
#include "MakersDozen/Tools/Motion/FbxReader.h"

namespace MakersDozen::Tools::Motion {
namespace {

using Common::ToolErrorCode;
using Common::ToolResult;
using Common::Vec3d;
using Test::expectNear;

constexpr double TOLERANCE = 1e-5;

/// Hips 100 above the ground, a thigh 10 to the side and a shin 40 along the thigh's own X. A pre-rotation of -90
/// degrees about Z hangs the thigh down. Over one second at 30 frames a second the thigh turns evenly by 90 degrees
/// about Z, to stick out sideways, and the hips rise by 30.
constexpr std::string_view HEAD = R"(; FBX 7.4.0 project file
FBXHeaderExtension:  {
	FBXHeaderVersion: 1003
	FBXVersion: 7400
}
GlobalSettings:  {
	Version: 1000
	Properties70:  {
		P: "UpAxis", "int", "Integer", "",1
		P: "UpAxisSign", "int", "Integer", "",1
		P: "FrontAxis", "int", "Integer", "",2
		P: "FrontAxisSign", "int", "Integer", "",1
		P: "CoordAxis", "int", "Integer", "",0
		P: "CoordAxisSign", "int", "Integer", "",1
		P: "UnitScaleFactor", "double", "Number", "",1
		P: "TimeMode", "enum", "", "",6
	}
}
Objects:  {
	NodeAttribute: 11, "NodeAttribute::", "LimbNode" {
		TypeFlags: "Skeleton"
	}
	NodeAttribute: 12, "NodeAttribute::", "LimbNode" {
		TypeFlags: "Skeleton"
	}
	NodeAttribute: 13, "NodeAttribute::", "LimbNode" {
		TypeFlags: "Skeleton"
	}
	Model: 5, "Model::Floor", "Null" {
		Version: 232
	}
	Model: 1, "Model::Hips", "LimbNode" {
		Version: 232
		Properties70:  {
			P: "Lcl Translation", "Lcl Translation", "", "A",0,100,0
		}
	}
	Model: 2, "Model::Thigh", "LimbNode" {
		Version: 232
		Properties70:  {
			P: "RotationActive", "bool", "", "",1
			P: "PreRotation", "Vector3D", "Vector", "",0,0,-90
			P: "Lcl Translation", "Lcl Translation", "", "A",10,0,0
		}
	}
	Model: 3, "Model::Shin", "LimbNode" {
		Version: 232
		Properties70:  {
			P: "Lcl Translation", "Lcl Translation", "", "A",40,0,0
		}
	}
)";

constexpr std::string_view MOTION = R"(	AnimationStack: 20, "AnimStack::Take 001", "" {
		Properties70:  {
			P: "LocalStart", "KTime", "Time", "",0
			P: "LocalStop", "KTime", "Time", "",46186158000
		}
	}
	AnimationLayer: 21, "AnimLayer::BaseLayer", "" {
	}
	AnimationCurveNode: 22, "AnimCurveNode::R", "" {
		Properties70:  {
			P: "d|X", "Number", "", "A",0
			P: "d|Y", "Number", "", "A",0
			P: "d|Z", "Number", "", "A",0
		}
	}
	AnimationCurveNode: 23, "AnimCurveNode::T", "" {
		Properties70:  {
			P: "d|X", "Number", "", "A",0
			P: "d|Y", "Number", "", "A",100
			P: "d|Z", "Number", "", "A",0
		}
	}
	AnimationCurve: 24, "AnimCurve::", "" {
		Default: 0
		KeyVer: 4009
		KeyTime: *2 {
			a: 0,46186158000
		}
		KeyValueFloat: *2 {
			a: 0,90
		}
		KeyAttrFlags: *1 {
			a: 260
		}
		KeyAttrDataFloat: *4 {
			a: 0,0,0,0
		}
		KeyAttrRefCount: *1 {
			a: 2
		}
	}
	AnimationCurve: 25, "AnimCurve::", "" {
		Default: 100
		KeyVer: 4009
		KeyTime: *2 {
			a: 0,46186158000
		}
		KeyValueFloat: *2 {
			a: 100,130
		}
		KeyAttrFlags: *1 {
			a: 260
		}
		KeyAttrDataFloat: *4 {
			a: 0,0,0,0
		}
		KeyAttrRefCount: *1 {
			a: 2
		}
	}
)";

/// A bind pose in which the thigh sticks out sideways already.
constexpr std::string_view BIND_POSE = R"(	Pose: 30, "Pose::BIND_POSES", "BindPose" {
		Type: "BindPose"
		Version: 100
		NbPoseNodes: 3
		PoseNode:  {
			Node: 1
			Matrix: *16 {
				a: 1,0,0,0,0,1,0,0,0,0,1,0,0,100,0,1
			}
		}
		PoseNode:  {
			Node: 2
			Matrix: *16 {
				a: 1,0,0,0,0,1,0,0,0,0,1,0,10,100,0,1
			}
		}
		PoseNode:  {
			Node: 3
			Matrix: *16 {
				a: 1,0,0,0,0,1,0,0,0,0,1,0,50,100,0,1
			}
		}
	}
)";

constexpr std::string_view BONE_LINKS = R"(}
Connections:  {
	C: "OO",5,0
	C: "OO",1,0
	C: "OO",2,1
	C: "OO",3,2
	C: "OO",11,1
	C: "OO",12,2
	C: "OO",13,3
)";

constexpr std::string_view MOTION_LINKS = R"(	C: "OO",21,20
	C: "OO",22,21
	C: "OO",23,21
	C: "OP",22,2, "Lcl Rotation"
	C: "OP",23,1, "Lcl Translation"
	C: "OP",24,22, "d|Z"
	C: "OP",25,23, "d|Y"
)";

std::string file(std::string_view extra = {}) {
    return std::string(HEAD) + std::string(MOTION) + std::string(extra) + std::string(BONE_LINKS) +
           std::string(MOTION_LINKS) + "}\n";
}

ToolResult<MotionTake> read(std::string_view text) {
    return readFbx(std::as_bytes(std::span(text)));
}

Vec3d shinAt(const MotionTake& take, std::size_t frame) {
    return worldPose(take.m_skeleton, framePose(take, frame)).at(2).translation;
}

TEST(FbxReaderTest, ReadsTheBonesAndPutsEachJointWhereTheFileMovesIt) {
    const auto take = read(file());
    ASSERT_TRUE(take) << take.error().m_message;
    EXPECT_EQ(take.value().m_skeleton.m_names, (std::vector<std::string>{"Hips", "Thigh", "Shin"}));
    EXPECT_EQ(take.value().m_skeleton.m_parents, (std::vector<std::int32_t>{-1, 0, 1}));
    EXPECT_NEAR(take.value().m_frameSeconds, 1.0 / 30.0, 1e-12);
    ASSERT_EQ(frameCount(take.value()), 31u);
    const double diagonal = 40.0 / std::numbers::sqrt2;
    expectNear(shinAt(take.value(), 0), {10.0, 60.0, 0.0}, TOLERANCE);
    expectNear(shinAt(take.value(), 15), {10.0 + diagonal, 115.0 - diagonal, 0.0}, TOLERANCE);
    expectNear(shinAt(take.value(), 30), {50.0, 130.0, 0.0}, TOLERANCE);
}

TEST(FbxReaderTest, RestsInThePoseWithoutTheAnimation) {
    const auto take = read(file());
    ASSERT_TRUE(take) << take.error().m_message;
    const auto rest = restWorldPose(take.value().m_skeleton);
    expectNear(rest.at(0).translation, {0.0, 100.0, 0.0}, TOLERANCE);
    expectNear(rest.at(2).translation, {10.0, 60.0, 0.0}, TOLERANCE);
}

TEST(FbxReaderTest, RestsInTheBindPoseWhenThereIsOne) {
    const auto take = read(file(BIND_POSE));
    ASSERT_TRUE(take) << take.error().m_message;
    expectNear(restWorldPose(take.value().m_skeleton).at(2).translation, {50.0, 100.0, 0.0}, TOLERANCE);
    // At the start the thigh hangs, a quarter turn from its bind pose.
    const Common::Mat3d thigh = framePose(take.value(), 0)[1].rotation;
    expectNear(thigh * Vec3d{1.0, 0.0, 0.0}, {0.0, -1.0, 0.0}, TOLERANCE);
    expectNear(shinAt(take.value(), 0), {10.0, 60.0, 0.0}, TOLERANCE);
}

TEST(FbxReaderTest, RestsInTheRestPoseOfAnotherFileOnItsOwnBoneLengths) {
    // The other file's thigh sticks out sideways at rest, and its shin is a tenth as far away.
    std::string other = file(BIND_POSE);
    other.replace(other.find("10,100,0,1"), 10, "10,130,0,1");
    other.replace(other.find("50,100,0,1"), 10, "14,130,0,1");
    const std::string own = file();
    const auto take = readFbx(std::as_bytes(std::span(own)), std::as_bytes(std::span(other)));
    ASSERT_TRUE(take) << take.error().m_message;
    const auto rest = restWorldPose(take.value().m_skeleton);
    expectNear(rest.at(1).translation, {10.0, 100.0, 0.0}, TOLERANCE);
    expectNear(rest.at(2).translation, {50.0, 100.0, 0.0}, TOLERANCE);
    expectNear(shinAt(take.value(), 0), {10.0, 60.0, 0.0}, TOLERANCE);
    expectNear(shinAt(take.value(), 30), {50.0, 130.0, 0.0}, TOLERANCE);
}

TEST(FbxReaderTest, RefusesAFileCutShort) {
    const std::string whole = file();
    const auto take = read(std::string_view(whole).substr(0, whole.size() / 2));
    ASSERT_FALSE(take);
    EXPECT_EQ(take.error().m_code, ToolErrorCode::INVALID_DATA);
    EXPECT_FALSE(take.error().m_message.empty());
}

TEST(FbxReaderTest, RefusesAFileWithoutBonesOrAnimation) {
    const auto still = read(std::string(HEAD) + std::string(BONE_LINKS) + "}\n");
    ASSERT_FALSE(still);
    EXPECT_EQ(still.error().m_message, "the file has no animation");
    const auto text = read("; FBX 7.4.0 project file\nObjects:  {\n}\n");
    ASSERT_FALSE(text);
    EXPECT_EQ(text.error().m_message, "the file has no bones");
}

}  // namespace
}  // namespace MakersDozen::Tools::Motion
