"""Export a HarmonyRL model to the ONNX graphs the C++ library runs."""

import shutil
from pathlib import Path
from typing import Annotated

import onnx
import torch
import typer
from harmonyrl.models import ChordPolicy
from huggingface_hub import hf_hub_download
from huggingface_hub.errors import RemoteEntryNotFoundError

from graphs import INPUTS, OUTPUTS, Decoder, Encoder, Heads, dynamic_shapes, example_inputs

CONFIG_FILES = ("config.json", "generation_config.json")


def main(
	model: Annotated[str, typer.Argument(help="Hub repository or local model directory.")],
	output: Annotated[Path, typer.Argument(help="Directory to write the ONNX model into.")],
	revision: Annotated[str | None, typer.Option(help="Hub revision to export.")] = None,
) -> None:
	"""Write encoder.onnx, decoder.onnx, heads.onnx, and the model's config files to OUTPUT."""
	policy = ChordPolicy.from_pretrained(model, revision=revision)
	modules = {"encoder": Encoder(policy), "decoder": Decoder(policy), "heads": Heads(policy)}
	inputs = example_inputs(policy)
	shapes = dynamic_shapes()
	output.mkdir(parents=True, exist_ok=True)

	for name, module in modules.items():
		path = output / f"{name}.onnx"
		torch.onnx.export(
			module.eval(),
			inputs[name],
			path,
			input_names=INPUTS[name],
			output_names=OUTPUTS[name],
			dynamic_shapes=shapes[name],
			external_data=False,
		)
		onnx.checker.check_model(path, full_check=True)

	for filename in CONFIG_FILES:
		source = _config_file(model, filename, revision)
		if source is not None:
			shutil.copyfile(source, output / filename)


def _config_file(model: str, filename: str, revision: str | None) -> Path | None:
	local = Path(model)
	if local.is_dir():
		path = local / filename
		return path if path.is_file() else None

	try:
		return Path(hf_hub_download(model, filename, revision=revision))
	except RemoteEntryNotFoundError:
		return None


if __name__ == "__main__":
	typer.run(main)
