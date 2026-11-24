"""ChordPolicy split into the graphs the C++ library runs: encoder, decoder, and heads."""

import torch
from harmonyrl.models import ChordPolicy
from harmonyrl.models.batch import Batch
from harmonyrl.models.features import IGNORE
from harmonyrl.schema import HEAD_VALUES
from torch import Tensor, nn
from torch.export import Dim

FRAME_INPUTS = ("onset", "octave", "bar_position", "beat_strength", "mode", "key_start")
MELODY_INPUTS = ("beats_per_bar", "beat_unit", "section", "tempo")

INPUTS = {
	"encoder": ("pitch_classes", *FRAME_INPUTS, "frame_mask", *MELODY_INPUTS),
	"decoder": ("frames", "frame_mask", "starts", "values", "event_mask"),
	"heads": ("states", "values"),
}
OUTPUTS = {
	"encoder": ("frames",),
	"decoder": ("states",),
	"heads": tuple(f"logits_{head}" for head in HEAD_VALUES),
}


class Encoder(nn.Module):
	"""Frame states of melodies."""

	def __init__(self, policy: ChordPolicy) -> None:
		super().__init__()
		self.policy = policy

	def forward(
		self,
		pitch_classes: Tensor,
		onset: Tensor,
		octave: Tensor,
		bar_position: Tensor,
		beat_strength: Tensor,
		mode: Tensor,
		key_start: Tensor,
		frame_mask: Tensor,
		beats_per_bar: Tensor,
		beat_unit: Tensor,
		section: Tensor,
		tempo: Tensor,
	) -> Tensor:
		empty = torch.empty(0, dtype=torch.long)
		batch = Batch(
			pitch_classes=pitch_classes,
			onset=onset,
			octave=octave,
			bar_position=bar_position,
			beat_strength=beat_strength,
			mode=mode,
			key_start=key_start,
			frame_mask=frame_mask,
			beats_per_bar=beats_per_bar,
			beat_unit=beat_unit,
			section=section,
			tempo=tempo,
			starts=empty,
			values=empty,
			masks={},
			event_mask=empty,
		)

		return self.policy.encode(batch)


class Decoder(nn.Module):
	"""Decoder states of chord events, each seeing the events before it."""

	def __init__(self, policy: ChordPolicy) -> None:
		super().__init__()
		self.policy = policy

	def forward(
		self,
		frames: Tensor,
		frame_mask: Tensor,
		starts: Tensor,
		values: Tensor,
		event_mask: Tensor,
	) -> Tensor:
		return self.policy.event_states(frames, frame_mask, starts, values, event_mask)


class Heads(nn.Module):
	"""Unmasked logits of every head, each given the values of the heads before it."""

	def __init__(self, policy: ChordPolicy) -> None:
		super().__init__()
		self.policy = policy

	def forward(self, states: Tensor, values: Tensor) -> tuple[Tensor, ...]:
		policy = self.policy
		values = torch.where(values == IGNORE, policy.not_predicted, values)
		logits = []

		for index, output in enumerate(policy.outputs):
			logits.append(output(states).float())
			if index < len(policy.chosen):
				states = states + policy.chosen[index](values[:, index])

		return tuple(logits)


def example_inputs(policy: ChordPolicy) -> dict[str, tuple[Tensor, ...]]:
	"""Inputs to trace each graph with. Sizes differ and exceed 1 so that no axis specializes."""
	batch, frames, events, rows = 2, 40, 7, 5
	heads = len(HEAD_VALUES)
	dim = policy.config.dim
	long = torch.long

	encoder = (
		torch.rand(batch, frames, 12),
		*(torch.zeros(batch, frames, dtype=long) for _ in FRAME_INPUTS),
		torch.ones(batch, frames, dtype=torch.bool),
		*(torch.zeros(batch, dtype=long) for _ in MELODY_INPUTS),
	)
	decoder = (
		torch.rand(batch, frames, dim),
		torch.ones(batch, frames, dtype=torch.bool),
		torch.arange(events).expand(batch, events).contiguous(),
		torch.zeros(batch, events, heads, dtype=long),
		torch.ones(batch, events, dtype=torch.bool),
	)
	head_inputs = (torch.rand(rows, dim), torch.zeros(rows, heads, dtype=long))

	return {"encoder": encoder, "decoder": decoder, "heads": head_inputs}


def dynamic_shapes() -> dict[str, dict[str, dict[int, Dim]]]:
	"""Dynamic axes of each graph's inputs: batch and frames or events, or rows of states."""
	shapes = {graph: {name: _leading(2) for name in names} for graph, names in INPUTS.items()}
	shapes["encoder"].update({name: _leading(1) for name in MELODY_INPUTS})
	shapes["heads"] = {name: _leading(1) for name in INPUTS["heads"]}

	return shapes


def _leading(count: int) -> dict[int, Dim]:
	return dict.fromkeys(range(count), Dim.DYNAMIC)
