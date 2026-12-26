# AI-assisted diagnosis

Start with a [regular test report](../automated/README.md) or an [isolated frame capture](../manual/README.md). These commands are separate from the automated test suite. An assistant can suggest a cause. Only a fresh measurement or a reproducible check can confirm it.

## Make a portable case

```sh
python3 debug/automated/run.py --deep --out build/baseline
python3 debug/ai/case.py --suite build/baseline/report.json
python3 debug/ai/case.py --frames build/match-A/frames.csv --compare build/match-B/frames.csv --hz 144 > build/triage.txt
```

This works offline without an AI service. Review the text and share it with a coding assistant if desired. The case contains fixed check names, outcomes, times, seed, source pointers and numeric frame summaries. It excludes free-form failure messages, environment variables, file contents, chat and local paths. For a pair of recordings it computes changes as B minus A. Use identical input and settings for both except the variable being tested.

## Ask a local model

With a running local Ollama installation, choose an already installed model using its **exact** name in `ollama list`. Replace the sample tags below with your own. The tool uses the [local generation API](https://docs.ollama.com/api/generate) and [structured output](https://docs.ollama.com/capabilities/structured-outputs).

```sh
python3 debug/ai/review.py --model qwen3:4b --cpu --suite build/baseline/report.json --out build/review.json
python3 debug/ai/review.py --model qwen3:4b --frames build/match-A/frames.csv --compare build/match-B/frames.csv --hz 144
python3 debug/ai/review.py --model qwen3.5:4b --image build/portrait.png --out build/layout.json
```

The last example explicitly supplies an image for a vision-capable model. Review the image for personal data first. Use a PNG or JPEG up to 8 MiB. To convert a local BMP capture with ImageMagick, run `magick build/match-A/match.bmp build/portrait.png`.

The reviewer contacts only `127.0.0.1:11434`. It checks the installed tag and model metadata, rejects cloud models and never downloads a model. Use a trusted local service. `--cpu` requests CPU inference. Stop the game before running large models on a shared GPU.

The JSON response labels the opinion unverified. It includes a test selected from the supplied experiments, a hypothesis, a way to disprove it and evidence IDs. The tool rejects invented evidence IDs. It cannot verify the model's interpretation, execute the suggested test or edit the game. If the service is unavailable, the offline case still works.
