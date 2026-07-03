# Genera el PDF del Documento de Interfaz (ICD) desde el Markdown fuente.
#
#   make            -> ROVER-ICD-v<VERSION>.pdf
#   make VERSION=1.1
#   make PDF_ENGINE=xelatex     (mejor soporte Unicode si lo tenés)
#   make clean
#
# Requisitos: pandoc + un motor LaTeX (pdflatex por defecto; xelatex/lualatex
# también sirven). El Markdown es la fuente versionada; el PDF es un artefacto.

VERSION    ?= 1.0
FW_VERSION ?= 0.1.0
PDF_ENGINE ?= pdflatex
DATE       := $(shell date +%Y-%m-%d)

SRC := ICD.md
OUT := ROVER-ICD-v$(VERSION).pdf

.PHONY: pdf clean
pdf: $(OUT)

$(OUT): $(SRC) Makefile
	pandoc $(SRC) -o $(OUT) \
	  --pdf-engine=$(PDF_ENGINE) \
	  --toc --toc-depth=3 --number-sections \
	  -V geometry:margin=2.5cm \
	  -V colorlinks=true -V linkcolor=RoyalBlue -V urlcolor=RoyalBlue \
	  -V papersize=a4 \
	  -M title="ROVER 2026 - Documento de Interfaz (ICD)" \
	  -M subtitle="Protocolo TC/TM - v$(VERSION) (firmware $(FW_VERSION))" \
	  -M date="$(DATE)"
	@echo "Generado: $(OUT)"

clean:
	rm -f ROVER-ICD-v*.pdf
