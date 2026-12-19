from pathlib import Path
import subprocess
import sys


def main():
    generator, output_directory, stamp, *metadata = sys.argv[1:]
    subprocess.run(
        [generator, "-input", *metadata, "-output", output_directory], check=True
    )
    # Make the generated projection a prerequisite of compiling the backend.
    Path(stamp).write_text("/* C++/WinRT projection generated. */\n", encoding="ascii")


if __name__ == "__main__":
    main()
