# -*- coding: utf-8; indent-tabs-mode: t -*-
#############################################################################
# Makefile for translations
#
# Copyright © 2012-2020 The TSC Contributors
#############################################################################
#
# This program is free software; you can redistribute it and/or modify
# it under the terms of the GNU General Public License as published by
# the Free Software Foundation; either version 3 of the License, or
# (at your option) any later version.
#
# You should have received a copy of the GNU General Public License
# along with this program.  If not, see <http://www.gnu.org/licenses/>.

TSC_SOURCE_FILES = $(shell find ../../src \( -name '*.cpp' -o -name '*.hpp' \) | LC_ALL=C sort)
PO_FILES = $(wildcard *.po)
POT_FILE ?= Secretchronicles.pot

checkpo:
	@set -e; for pofile in $(PO_FILES); do \
		printf '%s: ' "$$pofile"; \
		msgfmt -o /dev/null -c --statistics "$$pofile"; \
	done

# Compare with fresh source and game data without updating the translator template.
check-translations:
	@set -e; scratch=$$(mktemp -d "$${TMPDIR:?}/tsc-translations.XXXXXX"); \
	trap 'rm -rf "$$scratch"' EXIT; \
	$(MAKE) potfile POT_FILE="$$scratch/current.pot"; \
	msgcmp --use-untranslated --no-fuzzy-matching Secretchronicles.pot "$$scratch/current.pot"; \
	for pofile in $(PO_FILES); do \
		msgfmt -o "$$scratch/current.mo" -c --statistics "$$pofile"; \
		python3 check-markup.py "$$scratch/current.mo" "$$pofile"; \
		msgcmp --no-fuzzy-matching "$$pofile" "$$scratch/current.pot"; \
	done

# Note that strictly the .po files depend on the .pot file, but the
# .pot file should only ever be updated on purpose and not as part of
# updating the .po files, as it is the reference file for all
# translators and thus must stay the same. Changes in it require all
# translators to review their translation. Also, it is likely that
# translators will not send in the changed .pot file. Therefore this
# task is not a file task on the .pot file; the .po files depend on
# the .pot file, and it would be autocalled that way when calling
# make on a .po file.
potfile:
	xgettext \
		--add-comments="TRANS:" \
		--language=C++ \
		--escape \
		--from-code=UTF-8 \
		--keyword=_ \
		--keyword=N_ \
		--keyword=UTF8_ \
		--keyword=PL_:1,2 \
		--keyword=C_:1c,2 \
		--copyright-holder='The TSC Contributors' \
		--package-name='Secretchronicles' \
		$(TSC_SOURCE_FILES) -o "$(POT_FILE).tmp"
	python3 extract-image-names.py >> "$(POT_FILE).tmp"
	python3 extract-game-data.py >> "$(POT_FILE).tmp"
	msguniq "$(POT_FILE).tmp" -o "$(POT_FILE)"
	rm "$(POT_FILE).tmp"

%.po: Secretchronicles.pot
	msgmerge -U $@ $<

.PHONY: potfile checkpo check-translations
