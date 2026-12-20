revision=86e2f332419ff015f4cc9f1bb7843b02d5f7a5ed
dir=build/regulated-$revision
if [[ ! -d $dir/.git ]]; then
    git clone --no-checkout https://github.com/OpenCyphal/public_regulated_data_types.git "$dir"
fi
git -C "$dir" checkout --detach "$revision"
