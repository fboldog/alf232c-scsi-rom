#!/bin/sh
# Makes $ALFTEST_DIR/big.hdf: 6 GB (sparse), DH2 reaches past 4 GB.
cd "$ALFTEST_DIR" || exit 1
rdbtool big.hdf create size=6Gi + init rdb_cyls=2
rdbtool big.hdf add size=200MiB name=DH0 dostype=DOS3 bootable=True pri=0 \
    + add size=3800MiB name=DH1 dostype=DOS3 + add size=1900MiB name=DH2 dostype=DOS3 + info
