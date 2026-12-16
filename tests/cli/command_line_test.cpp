#include <gtest/gtest.h>

#include <string>
#include <vector>

#include "bnote/cli/command_line.h"

namespace {

using bnote::CommandKind;
using bnote::parseCommandLine;

} // namespace

TEST(CommandLineTest, NoArgumentsRunsEditor) {
    EXPECT_EQ(parseCommandLine({}).kind, CommandKind::Run);
}

TEST(CommandLineTest, HelpFlagsRequestHelp) {
    EXPECT_EQ(parseCommandLine({"-h"}).kind, CommandKind::Help);
    EXPECT_EQ(parseCommandLine({"--help"}).kind, CommandKind::Help);
}

TEST(CommandLineTest, VersionFlagsRequestVersion) {
    EXPECT_EQ(parseCommandLine({"-v"}).kind, CommandKind::Version);
    EXPECT_EQ(parseCommandLine({"--version"}).kind, CommandKind::Version);
}

TEST(CommandLineTest, DeleteTakesAnyNumberOfTargets) {
    EXPECT_EQ(parseCommandLine({"--delete"}).kind, CommandKind::Delete);
    EXPECT_TRUE(parseCommandLine({"--delete"}).targets.empty());
    const auto command = parseCommandLine({"--delete", "a.txt", "notes"});
    EXPECT_EQ(command.kind, CommandKind::Delete);
    EXPECT_EQ(command.targets, (std::vector<std::string>{"a.txt", "notes"}));
}

TEST(CommandLineTest, UnknownArgumentIsAnErrorNamingIt) {
    const auto command = parseCommandLine({"--bogus"});

    EXPECT_EQ(command.kind, CommandKind::Error);
    EXPECT_NE(command.message.find("--bogus"), std::string::npos);
}

TEST(CommandLineTest, UninstallFlagsTakeNoOtherArguments) {
    EXPECT_EQ(parseCommandLine({"--uninstall"}).kind, CommandKind::Uninstall);
    EXPECT_EQ(parseCommandLine({"--uninstall-clean"}).kind, CommandKind::UninstallClean);
    EXPECT_EQ(parseCommandLine({"--uninstall", "extra"}).kind, CommandKind::Error);
    EXPECT_EQ(parseCommandLine({"--uninstall-clean", "extra"}).kind, CommandKind::Error);
}

TEST(CommandLineTest, ListFlagRequestsListing) {
    EXPECT_EQ(parseCommandLine({"--list"}).kind, CommandKind::List);
    EXPECT_EQ(parseCommandLine({"--list", "extra"}).kind, CommandKind::Error);
}

TEST(CommandLineTest, ControlsFlagRequestsControls) {
    EXPECT_EQ(parseCommandLine({"--controls"}).kind, CommandKind::Controls);
    EXPECT_EQ(parseCommandLine({"--controls", "extra"}).kind, CommandKind::Error);
}

TEST(CommandLineTest, OpenWithoutTargetHasNoTarget) {
    const auto command = parseCommandLine({"--open"});
    EXPECT_EQ(command.kind, CommandKind::Open);
    EXPECT_FALSE(command.target.has_value());
}

TEST(CommandLineTest, OpenKeepsItsTarget) {
    const auto command = parseCommandLine({"--open", "C:\\notes.txt"});
    EXPECT_EQ(command.kind, CommandKind::Open);
    EXPECT_EQ(command.target, std::optional<std::string>("C:\\notes.txt"));
}

TEST(CommandLineTest, OpenTakesAtMostOneTarget) {
    EXPECT_EQ(parseCommandLine({"--open", "a", "b"}).kind, CommandKind::Error);
}
