class ApolloVersion {
  constructor(release = null, version = null) {
    if (release) {
      this.release = release;
      this.version = release.tag_name;
      this.versionName = release.name;
      this.versionTag = release.tag_tag;
    } else if (version) {
      this.release = null;
      this.version = version;
      this.versionName = null;
      this.versionTag = null;
    } else {
      throw new Error('Either release or version must be provided');
    }
    this.versionParts = this.parseVersion(this.version);
    this.versionMajor = this.versionParts ? this.versionParts[0] : null;
    this.versionMinor = this.versionParts ? this.versionParts[1] : null;
    this.versionPatch = this.versionParts ? this.versionParts[2] : null;
    this.versionIncremental = this.versionParts ? this.versionParts[3] : null;
  }

  // apollo-lts: semver-style parsing so that pre-releases sort below the release they precede:
  // 1.0.0-dev.0 < 1.0.0-alpha.N < 1.0.0-beta.N < 1.0.0-rc.N < 1.0.0 (stable) < 1.0.1-rc.1.
  // versionParts keeps the upstream shape [major, minor, patch, incremental?] for existing callers.
  parseVersion(version) {
    const parsed = this.parseFull(version);
    if (!parsed) {
      return null;
    }
    const parts = parsed.core.slice();
    if (parsed.pre) {
      parts.push(parsed.pre.num);
    }
    return parts;
  }

  parseFull(version) {
    if (!version || typeof version !== 'string') {
      return null;
    }
    let v = version.trim();
    if (v.indexOf("v") === 0) {
      v = v.substring(1);
    }

    const dash = v.indexOf('-');
    const mainVer = dash >= 0 ? v.substring(0, dash) : v;
    const preVer = dash >= 0 ? v.substring(dash + 1) : '';
    const core = mainVer.split('.').map(i => parseInt(i, 10));
    while (core.length < 3) {
      core.push(0);
    }
    if (core.length > 3 || core.some(n => isNaN(n))) {
      return null;
    }

    let pre = null;
    if (preVer) {
      // e.g. "rc.2", "beta.1", "dev.0-g1234abc"
      const [prefix, numStr] = preVer.split('-')[0].split('.');
      const ranks = { dev: 0, alpha: 1, beta: 2, rc: 3 };
      const num = parseInt(numStr, 10);
      pre = {
        rank: Object.prototype.hasOwnProperty.call(ranks, prefix) ? ranks[prefix] : 0,
        num: isNaN(num) ? 0 : num
      };
    }
    return { core, pre };
  }

  // Returns 1 if a > b, -1 if a < b, 0 if equal or unparsable.
  static compareParsed(a, b) {
    if (!a || !b) {
      return 0;
    }
    for (let i = 0; i < 3; i++) {
      if (a.core[i] !== b.core[i]) {
        return a.core[i] > b.core[i] ? 1 : -1;
      }
    }
    // A stable release (no pre-release part) is greater than any pre-release of the same version.
    const aRank = a.pre ? a.pre.rank : Infinity;
    const bRank = b.pre ? b.pre.rank : Infinity;
    if (aRank !== bRank) {
      return aRank > bRank ? 1 : -1;
    }
    if (a.pre && b.pre && a.pre.num !== b.pre.num) {
      return a.pre.num > b.pre.num ? 1 : -1;
    }
    return 0;
  }

  // apollo-lts: always compares the full version, including the pre-release part (rc < stable).
  // `checkIncremental` is kept for call-site compatibility and no longer changes the result.
  isGreater(otherVersion, checkIncremental) {
    let other;
    if (otherVersion instanceof ApolloVersion) {
      other = this.parseFull(otherVersion.version);
    } else if (typeof otherVersion === 'string') {
      other = this.parseFull(otherVersion);
    } else {
      throw new Error('Invalid argument: otherVersion must be a ApolloVersion object or a version string');
    }
    return ApolloVersion.compareParsed(this.parseFull(this.version), other) > 0;
  }
}

export default ApolloVersion;
