#!/usr/bin/env python3
"""Compatibility entry point for the single three-mode application."""
import runpy

if __name__ == '__main__':
    runpy.run_module('package_pak3d_from_2d', run_name='__main__')
