# Copyright (c) Meta Platforms, Inc. and affiliates.
#
# This source code is licensed under the MIT license found in the
# LICENSE file in the root directory of this source tree.

# RUN: bash %S/symbolicator-test.sh %S %T %hermes --direct-only
# REQUIRES: interpreter && !qemu_mode && !windows && direct_bcgen
# shellcheck shell=bash
