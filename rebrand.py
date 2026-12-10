#!/usr/bin/env python3
"""
Comprehensive rebranding script for OrbitOS
Replaces all OrbitOS references with OrbitOS throughout the codebase
"""

import os
import re
import sys
from pathlib import Path

# Replacement mappings
REPLACEMENTS = [
    # Main brand names
    ("OrbitOS", "OrbitOS"),
    ("orbitos", "orbitos"),
    ("Orbit", "Orbit"),

    # URLs
    ("https://www.orbitos.com/", "https://github.com/Tanjiro-77/OrbitOS"),
    ("https://docs.orbitos.com/", "https://github.com/Tanjiro-77/OrbitOS/wiki"),
    ("https://gitlab.aiursoft.com/orbitos/orbitos", "https://github.com/Tanjiro-77/OrbitOS"),
    ("https://github.com/OrbitalOS/OrbitOS", "https://github.com/Tanjiro-77/OrbitOS"),

    # Email/Contact references
    ("OrbitalOS", "OrbitalOS"),

    # Slide show title
    ("ubiquity-slideshow-OrbitOS", "ubiquity-slideshow-OrbitOS"),
]

# Files to skip (binary files, etc.)
SKIP_EXTENSIONS = {'.png', '.jpg', '.jpeg', '.gif', '.ico', '.svg', '.iso', '.bin', '.img', '.squashfs'}

def should_process_file(filepath):
    """Check if file should be processed"""
    ext = filepath.suffix.lower()
    if ext in SKIP_EXTENSIONS:
        return False
    if filepath.name.startswith('.'):
        return False
    return True

def process_file(filepath):
    """Process a single file for replacements"""
    try:
        with open(filepath, 'r', encoding='utf-8') as f:
            content = f.read()
    except UnicodeDecodeError:
        return False, 0
    except Exception as e:
        print(f"Error reading {filepath}: {e}")
        return False, 0

    original_content = content
    changes = 0

    for old, new in REPLACEMENTS:
        # Count occurrences
        count = content.count(old)
        if count > 0:
            content = content.replace(old, new)
            changes += count

    if changes > 0 and content != original_content:
        try:
            with open(filepath, 'w', encoding='utf-8') as f:
                f.write(content)
        except Exception as e:
            print(f"Error writing {filepath}: {e}")
            return False, 0

    return True, changes

def main():
    root_dir = Path("C:/Users/arnav/OrbitOS")

    print("Starting OrbitOS rebranding...")
    print(f"Root directory: {root_dir}")
    print("=" * 60)

    total_files = 0
    total_changes = 0

    # Process all files
    for filepath in root_dir.rglob('*'):
        if not filepath.is_file():
            continue
        if not should_process_file(filepath):
            continue

        # Skip legacy-c-kernel directory
        if 'legacy-c-kernel' in str(filepath):
            continue

        success, changes = process_file(filepath)
        if success and changes > 0:
            print(f"Updated: {filepath.relative_to(root_dir)} ({changes} changes)")
            total_changes += changes
        total_files += 1

    print("=" * 60)
    print(f"Total files processed: {total_files}")
    print(f"Total changes made: {total_changes}")
    print("Rebranding complete!")

if __name__ == "__main__":
    main()